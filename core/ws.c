/* wsdc - nucleo WonderSwan: CPU V30MZ (interprete), bus, video por lineas, IRQ y timers.
 * Version 0.1: funcional basico. Sin audio, sin EEPROM, sin ventanas LCD, sin DMA.
 * Todo en una unidad de traduccion para que el compilador pueda inlinear el bus. */
#include "ws.h"
#include <stdlib.h>
#include <malloc.h>
#include <string.h>
#ifdef WS_TRACE
#include <stdio.h>
#endif

#define LINE_CYCLES 256
#define TOTAL_LINES 159

enum { ES = 0, CS = 1, SS = 2, DS = 3 };
enum { AX = 0, CX = 1, DX = 2, BX = 3, SP = 4, BP = 5, SI = 6, DI = 7 };

/* Estado de la CPU. Vive en una variable local mientras se ejecuta una linea: asi las escrituras a la memoria emulada
 * (punteros a bytes, que segun C pueden apuntar a cualquier cosa) no obligan a gcc a releer registros y flags. */
typedef struct {
    uint16_t r[8];
    uint16_t sr[4];
    uint16_t ip;
    uint8_t cf, pf, af, zf, sf, of, df, iff, tf;
    uint8_t halted;
    uint8_t chk;                  /* 1 = revisar IRQ/HLT/ciclos de GDMA antes de la siguiente instruccion (tras OUT, STI, POPF, IRET, HLT) */
    int cyc;
    int ovr;                      /* segmento forzado por prefijo, -1 = ninguno */
    uint8_t mod, reg, rm;
    uint16_t ea;
    uint8_t easeg;
} cpu_t;

struct ws {
    /* CPU: el bucle de ejecucion (run_line) trabaja sobre una copia local y la devuelve al acabar la linea */
    cpu_t c;
    int cyc_debt;                 /* ciclos que la CPU debe por un GDMA lanzado con OUT (se cobran al volver) */
    /* Campos calientes justo detras de la CPU: en SH4 los desplazamientos pequenos se direccionan sin
     * cargar constantes (el struct pesa ~1,5 MB y lo que va detras de los arrays grandes cuesta mas). */
    uint8_t *segp[16];
    uint32_t save_wr;             /* escrituras en SRAM/EEPROM (partida): el frontend guarda en la VMU cuando cambia */
    uint32_t side;                /* contador de efectos (escrituras, IN/OUT, interrupciones): deteccion de bucles de espera */
    uint8_t irq_status;
    uint16_t keys;
    int line;
    /* Bucle de espera: instantanea en el ultimo salto hacia atras */
    uint16_t il_ip, il_cs;
    uint32_t il_side;
    int il_cyc, il_line;
    uint16_t il_r[8], il_sr[4], il_f;
    uint8_t il_armed;             /* la instantanea completa es de la vuelta anterior */
    uint8_t io[256];

    uint64_t icount;              /* solo con -DWS_PROFILE */

    /* Memoria */
    uint8_t iram[65536];
    uint8_t sram[8 * 65536];
    uint8_t dummy[65536];
    uint8_t *rom;
    uint32_t rom_banks;           /* potencia de 2 */
    /* ROM paginada (ws_load_rom_paged): rom = NULL y los bancos de 64 KB viven en una cache de pg_n huecos que se
     * rellena con pg_rd bajo demanda. Un banco mapeado en alguna ventana (pg_segbank) no se expulsa nunca. */
    uint8_t *pg_mem;
    int pg_n;
    ws_bank_reader pg_rd; void *pg_ctx;
    int16_t pg_slot[256];         /* banco -> hueco (-1 = no esta) */
    int16_t pg_bank[256];         /* hueco -> banco (-1 = libre) */
    uint32_t pg_stamp[256], pg_clock, pg_miss;
    int32_t pg_segbank[16];
    uint32_t sram_size;

    /* EEPROM: interna (puertos BA-BE; 128 B mono, 2 KB color) y de cartucho (C4-C8; segun tipo de guardado) */
    uint8_t ieep[2048]; int ieep_bytes;
    uint8_t ceep[2048]; int ceep_bytes;
    uint16_t ie_rd, ce_rd;                /* buffers de lectura (separados de los de escritura, que viven en io[]) */
    uint8_t ie_prot, ce_wen;
    uint8_t save_type;

    /* SDMA (DMA de sonido): copias de trabajo para poder repetir */
    uint32_t sd_src, sd_len;
    int sd_acc;
    uint8_t sd_live;              /* 1 = los puertos 4A-4C / 4E-50 devuelven la posicion y lo que queda del DMA, no lo escrito */
    int color;
    int vertical;

    /* Sistema */
    uint16_t hb_cnt, vb_cnt;

    /* Audio */
    uint16_t sctr[4];             /* cuentas atrás de cada canal (ciclos de 3.072 MHz) */
    uint8_t spos[4];              /* posición en la wavetable (0..31) */
    uint16_t lfsr;
    int sw_div, sw_cnt;
    int a_rate;                   /* Hz de salida */
    uint32_t a_cyc_rem;           /* resto fraccionario de ciclos por muestra */
    uint32_t a_acc;               /* acumulador línea->muestras */
    int dc_l, dc_r, dcp_l, dcp_r; /* bloqueador de continua */
    int16_t abuf[WS_AUDIO_RING * 2];
    uint32_t a_w, a_r;

    /* Video */
    uint8_t dpage[256];           /* paginas de 256 B de IRAM escritas: bit0 tiles, bit1 mapas/OAM */
    uint8_t tshadow[0xA000];      /* copia de 0x2000..0xBFFF para detectar cambios reales de tiles */
    uint8_t tcache[1024 * 64];    /* tiles decodificados: 8x8 indices de color */
    uint8_t tempty[1024];
    uint8_t tneed[1024];
    uint8_t tcacheB[1024 * 64];   /* version B de los tiles cambiados a mitad de frame (atlas B) */
    uint8_t temptyB[1024];
    uint8_t tvb[1024];            /* banda desde la que aplica la version B de cada tile (0xFF = solo A) */
    uint8_t tvbline[1024];        /* linea de la ultima escritura de esa version B */
    uint8_t tile_merge;
    uint8_t pf_delay, pf_seg;     /* cola de precarga: segmento de codigo que aun ve su banco viejo (ver out_cpu) */
    uint8_t *pf_new;           /* ws_set_scene_tile_merge: juntar reescrituras de un tile en lineas seguidas */    uint8_t tpending;             /* hay tiles cambiados a mitad de frame pendientes de pasar al atlas A */
    uint8_t tmode, tinit;
    uint8_t sig[20];
    int scene_on;
    int band_limit;
    int skip_render;
    uint8_t bopen;                /* la ultima banda esta abierta (pendiente de generar sus quads) */
    ws_scene_t scene;
    struct bsnap {                /* copia de mapas/OAM/scroll al abrir cada banda (los quads se generan al cerrarla) */
        uint8_t bg[2048], fg[2048], oam[512];
        uint8_t scx[2], scy[2], first, count;
        uint8_t sprset;          /* copia de la tabla de sprites (spr_lat) vigente en la banda */
        /* Las bandas que solo cambian el scroll (parallax) no copian los mapas: apuntan a la copia de una banda
         * anterior mientras esas paginas no se escriban. ref = banda que tiene la copia (-1 = capa sin copia),
         * base = direccion en IRAM de lo copiado. */
        int16_t ref[3];
        uint16_t base[3];
    } bsnap[WS_SCENE_MAX_BANDS];
    uint8_t mdirty;               /* capas cuyo mapa se ha escrito desde la ultima banda (bit0 BG, bit1 FG) */
    /* Copia interna de la tabla de sprites (como el hardware: se toma en la linea 142 y se usa para dibujar despues).
     * Dos copias: las bandas de la escena guardan cual estaba vigente al abrirse. */
    uint8_t spr_lat[2][512];
    uint8_t spr_lat_n[2], spr_cur, spr_newlatch;
    uint16_t pcache12[256];
    uint16_t pcache[256];
    uint8_t pshadow[512];
    uint8_t pvalid;
    uint8_t force_color;          /* consola Color aunque la cabecera diga mono (fichero .wsc) */
    uint32_t rtc_base;            /* RTC del cartucho: segundos (hora local) al empezar + frames emulados */
    uint32_t rtc_frames;
    uint8_t rtc_idx;              /* campo siguiente de la lectura de fecha/hora (comando 0x15) */
    uint8_t spr_conf;             /* escena: primera linea con sprites que la PVR no puede ordenar (255 = ninguna) */
    uint32_t badop_n;             /* opcodes sin implementar ejecutados (diagnostico) y el primero */
    uint8_t badop_op; uint16_t badop_cs, badop_ip;
    uint16_t fb[WS_STRIDE * WS_H] __attribute__((aligned(32)));
};

static uint16_t col12[4096];
static uint32_t exp8[256];
static uint8_t par8[256];         /* 1 = paridad par (PF) */
static uint8_t opclass[256];      /* bit0 = prefijo, bit1 = grupo ALU 0x00-0x3F */
static int col12_ready;

/* Camino caliente de la CPU: inlineado forzado (en SH4 cada llamada guarda/restaura registros). */
#define AI static inline __attribute__((always_inline))
#pragma GCC diagnostic ignored "-Wunused-parameter"   /* las funciones de la CPU reciben (w, c) aunque no usen los dos */

/* ---------------------------------------------------------------- bus */

AI uint8_t rd8(ws_t *w, uint32_t a) { return w->segp[(a >> 16) & 15][a & 0xFFFF]; }
AI void wr8(ws_t *w, uint32_t a, uint8_t v) {
    uint32_t s = (a >> 16) & 15;
    w->side++;
    if (s < 2) {
        w->save_wr += s;                                  /* segmento 1 = SRAM del cartucho */
        w->segp[s][a & 0xFFFF] = v;
        w->dpage[(a >> 8) & 255] |= (uint8_t)(!s * 7);   /* bit0: tiles, bit1: mapas/OAM, bit2: paleta (0xFE00-0xFFFF) */
    }
}
AI uint32_t phys(ws_t *w, cpu_t *c, int seg, uint16_t off) { return ((uint32_t)c->sr[seg] << 4) + off; }
AI uint16_t rd16p(ws_t *w, uint32_t a) { return rd8(w, a) | (rd8(w, a + 1) << 8); }
/* 16 bits: si ni el desplazamiento ni la direccion lineal estan en el ultimo byte (segmento o banco de 64 KB), los dos
 * bytes estan seguidos en el mismo bloque y se acceden con un solo calculo de direccion. Si no, byte a byte como antes. */
AI uint16_t rd16s(ws_t *w, cpu_t *c, int seg, uint16_t off) {
    uint32_t a = phys(w, c, seg, off);
    if (__builtin_expect(off != 0xFFFF && (a & 0xFFFF) != 0xFFFF, 1)) {
        const uint8_t *p = w->segp[(a >> 16) & 15] + (a & 0xFFFF);
        return (uint16_t)(p[0] | (p[1] << 8));
    }
    return rd8(w, a) | (rd8(w, phys(w, c, seg, (uint16_t)(off + 1))) << 8);
}
AI void wr16s(ws_t *w, cpu_t *c, int seg, uint16_t off, uint16_t v) {
    uint32_t a = phys(w, c, seg, off);
    if (__builtin_expect(off != 0xFFFF && (a & 0xFFFF) != 0xFFFF, 1)) {
        uint32_t s = (a >> 16) & 15;
        w->side += 2;                                    /* igual que dos wr8 */
        if (s < 2) {
            uint8_t *p = w->segp[s] + (a & 0xFFFF);
            w->save_wr += s;
            p[0] = v & 0xFF; p[1] = v >> 8;
            uint8_t m = (uint8_t)(!s * 7);
            w->dpage[(a >> 8) & 255] |= m;
            w->dpage[((a + 1) >> 8) & 255] |= m;
        }
        return;
    }
    wr8(w, a, v & 0xFF);
    wr8(w, phys(w, c, seg, (uint16_t)(off + 1)), v >> 8);
}

/* Banco de la ROM paginada: de la cache, o se lee ahora (el juego espera; con lectores de disco es un tiron). */
static uint8_t *pg_get(ws_t *w, uint32_t bank) {
    int sl = w->pg_slot[bank];
    if (sl < 0) {
        int best = -1;
        for (int i = 0; i < w->pg_n; i++) {
            if (w->pg_bank[i] < 0) { best = i; break; }
            int pinned = 0;
            for (int k = 2; k < 16; k++) if (w->pg_segbank[k] == w->pg_bank[i]) { pinned = 1; break; }
            if (!pinned && (best < 0 || w->pg_stamp[i] < w->pg_stamp[best])) best = i;
        }
        sl = best;
        if (w->pg_bank[sl] >= 0) w->pg_slot[w->pg_bank[sl]] = -1;
        uint8_t *dst = w->pg_mem + ((uint32_t)sl << 16);
        if (w->pg_rd(w->pg_ctx, bank, dst) < 0) memset(dst, 0xFF, 65536);
        w->pg_bank[sl] = (int16_t)bank; w->pg_slot[bank] = (int16_t)sl;
        w->pg_miss++;
    }
    w->pg_stamp[sl] = ++w->pg_clock;
    return w->pg_mem + ((uint32_t)sl << 16);
}

static void remap(ws_t *w) {
    uint32_t mask = w->rom_banks - 1;
    w->segp[0] = w->iram;
    {   /* SRAM: el chip ignora los bits de banco que le sobran (32 KB: cualquier banco es el mismo chip) */
        uint32_t nb = w->sram_size > 65536 ? w->sram_size >> 16 : 1;
        w->segp[1] = w->sram + (((uint32_t)w->io[0xC1] & (nb - 1) & 7) << 16);
    }
    if (w->pg_mem) {                                   /* paginada: primero se fijan los bancos (no se expulsan), luego se piden */
        for (int s = 2; s < 16; s++)
            w->pg_segbank[s] = (int32_t)((s == 2 ? w->io[0xC2] : s == 3 ? w->io[0xC3] : (((w->io[0xC0] & 0x0F) << 4) | s)) & mask);
        for (int s = 2; s < 16; s++) w->segp[s] = pg_get(w, (uint32_t)w->pg_segbank[s]);
        return;
    }
    for (int s = 2; s < 16; s++) {
        uint32_t bank;
        if (s == 2) bank = w->io[0xC2];
        else if (s == 3) bank = w->io[0xC3];
        else bank = ((w->io[0xC0] & 0x0F) << 4) | s;
        w->segp[s] = w->rom ? w->rom + ((bank & mask) << 16) : w->dummy;
    }
}

/* Puertos C2/C3: solo cambia su ventana de 64 KB. Hay juegos que los tocan cientos de veces por frame (Beat Mania ~430). */
static void remap_seg(ws_t *w, int s) {
    uint32_t bank = (uint32_t)w->io[0xC0 + s] & (w->rom_banks - 1);
    if (w->pg_mem) { w->pg_segbank[s] = (int32_t)bank; w->segp[s] = pg_get(w, bank); }
    else w->segp[s] = w->rom ? w->rom + (bank << 16) : w->dummy;
}

static void raise_irq(ws_t *w, int bit) {
    if (w->io[0xB2] & (1 << bit)) w->irq_status |= 1 << bit;
}

/* ---------------------------------------------------------------- EEPROM (93Cxx)
 * Las operaciones se completan al instante: el estado devuelve siempre Ready y Done a 1 (WSdev documenta
 * esos dos bits con orden contradictorio entre paginas, asi que se ponen ambos). Direccion en palabras. */
static inline unsigned ee_get(const uint8_t *m, int bytes, unsigned wa) {
    unsigned o = (wa * 2) & (unsigned)(bytes - 1);
    return m[o] | (m[o + 1] << 8);
}
static inline void ee_set(uint8_t *m, int bytes, unsigned wa, unsigned v) {
    unsigned o = (wa * 2) & (unsigned)(bytes - 1);
    m[o] = v & 0xFF; m[o + 1] = (v >> 8) & 0xFF;
}

/* Interna: el bit de control elige la operacion. Con proteccion activa solo se pueden escribir los primeros 96 bytes. */
static void ie_ctl(ws_t *w, uint8_t v) {
    if (v & 0x60) w->save_wr++;                           /* escritura o borrado de la EEPROM interna */
    int abits = w->color ? 10 : 6;
    unsigned cmd = w->io[0xBC] | (w->io[0xBD] << 8), addr = cmd & ((1u << abits) - 1);
    unsigned data = w->io[0xBA] | (w->io[0xBB] << 8);
    int locked = w->ie_prot && addr * 2 >= 0x60;
    if (v & 0x80) w->ie_prot = 1;
    if (v & 0x10) w->ie_rd = ee_get(w->ieep, w->ieep_bytes, addr);
    else if ((v & 0x20) && !locked) ee_set(w->ieep, w->ieep_bytes, addr, data);
    else if ((v & 0x40) && !locked) ee_set(w->ieep, w->ieep_bytes, addr, 0xFFFF);
}

/* Cartucho: comando 93Cxx completo (opcode, direccion, EWEN/EWDS/WRAL/ERAL). */
static void ce_ctl(ws_t *w, uint8_t v) {
    if (!w->ceep_bytes || (v & 0x80) || __builtin_popcount(v & 0x70) != 1) return;
    int abits = w->ceep_bytes == 128 ? 6 : 10;
    unsigned cmd = w->io[0xC6] | (w->io[0xC7] << 8), addr = cmd & ((1u << abits) - 1);
    unsigned op = (cmd >> abits) & 3, sub = (cmd >> (abits - 2)) & 3;
    unsigned data = w->io[0xC4] | (w->io[0xC5] << 8);
    int words = w->ceep_bytes / 2;
    if (v & 0x60) w->save_wr++;                           /* escritura/borrado en la EEPROM del cartucho */
    if (v & 0x10) {                                   /* READ */
        if (op == 2) w->ce_rd = ee_get(w->ceep, w->ceep_bytes, addr);
    } else if (v & 0x20) {                            /* WRITE / WRAL */
        if (!w->ce_wen) return;
        if (op == 1) ee_set(w->ceep, w->ceep_bytes, addr, data);
        else if (op == 0 && sub == 1) for (int i = 0; i < words; i++) ee_set(w->ceep, w->ceep_bytes, i, data);
    } else {                                          /* operaciones cortas */
        if (op == 3) { if (w->ce_wen) ee_set(w->ceep, w->ceep_bytes, addr, 0xFFFF); }
        else if (op == 0) {
            if (sub == 0) w->ce_wen = 0;                                              /* EWDS */
            else if (sub == 3) w->ce_wen = 1;                                         /* EWEN */
            else if (sub == 2 && w->ce_wen) for (int i = 0; i < words; i++) ee_set(w->ceep, w->ceep_bytes, i, 0xFFFF);  /* ERAL */
        }
    }
}

/* ---------------------------------------------------------------- DMA
 * GDMA (0x40-0x48): se ejecuta entero al activarlo y la CPU se detiene 5 + 2*palabras ciclos. El origen no puede ser SRAM
 * ni ROM lenta (bit 3 de 0xA0): en ese caso el DMA termina sin copiar mas. El destino es siempre IRAM.
 * SDMA (0x4A-0x52): un byte cada 128/256/512/768 ciclos hacia el puerto 0x89 (canal 2); Hyper Voice no esta emulado
 * (el DMA avanza pero no suena). Hold no esta emulado. */
static void gdma_run(ws_t *w) {
    uint32_t src = (w->io[0x40] | (w->io[0x41] << 8) | ((w->io[0x42] & 0x0F) << 16)) & 0xFFFFE;
    uint32_t dst = (w->io[0x44] | (w->io[0x45] << 8)) & 0xFFFE;
    uint32_t len = (w->io[0x46] | (w->io[0x47] << 8)) & 0xFFFE;
    int dec = (w->io[0x48] & 0x40) != 0, words = 0;
    while (len) {
        uint32_t seg = (src >> 16) & 15;
        if (seg == 1 || (seg >= 2 && (w->io[0xA0] & 8))) break;
        wr8(w, dst, rd8(w, src));
        wr8(w, (dst + 1) & 0xFFFF, rd8(w, (src + 1) & 0xFFFFF));
        src = (src + (dec ? -2u : 2u)) & 0xFFFFE;
        dst = (dst + (dec ? -2u : 2u)) & 0xFFFE;
        len -= 2; words++;
    }
    w->io[0x40] = src & 0xFF; w->io[0x41] = (src >> 8) & 0xFF; w->io[0x42] = (src >> 16) & 0x0F;
    w->io[0x44] = dst & 0xFF; w->io[0x45] = (dst >> 8) & 0xFF;
    w->io[0x46] = len & 0xFF; w->io[0x47] = (len >> 8) & 0xFF;
    w->io[0x48] &= 0x7F;
    if (words) w->cyc_debt += 5 + 2 * words;
}

static void sdma_start(ws_t *w) {
    w->sd_src = (w->io[0x4A] | (w->io[0x4B] << 8) | ((w->io[0x4C] & 0x0F) << 16)) & 0xFFFFF;
    w->sd_len = (w->io[0x4E] | (w->io[0x4F] << 8) | ((w->io[0x50] & 0x0F) << 16)) & 0xFFFFF;
    w->sd_acc = 0;
    w->sd_live = 1;
    if (!w->sd_len) w->io[0x52] &= 0x7F;               /* con longitud 0 no se activa */
}

static void sdma_line(ws_t *w) {
    uint8_t c = w->io[0x52];
    if (!(c & 0x80)) return;
    static const int period[4] = { 768, 512, 256, 128 };
    int p = period[c & 3];
    w->sd_acc += LINE_CYCLES;
    while (w->sd_acc >= p && (w->io[0x52] & 0x80)) {
        w->sd_acc -= p;
        uint8_t b = rd8(w, w->sd_src);
        if (!(c & 0x10)) w->io[0x89] = b;               /* destino: canal 2 (voz) */
        w->sd_src = (w->sd_src + ((c & 0x40) ? 0xFFFFFu : 1u)) & 0xFFFFF;
        if (--w->sd_len == 0) {
            if (c & 0x08) sdma_start(w);                /* repetir: recarga desde los registros */
            else w->io[0x52] &= 0x7F;
        }
    }
}

/* RTC del cartucho (Seiko S-3511A en los juegos con el byte 13 de la cabecera = 1, p. ej. Dicing Knight Period, que
 * espera con IN 0xCA hasta ver el bit 7). Como Mednafen: siempre listo; el comando 0x15 devuelve en 0xCB, en BCD,
 * ano (desde 2000), mes, dia, dia de la semana, hora, minuto y segundo. La hora = rtc_base + frames / 75,47 Hz
 * (determinista en PC; la Dreamcast pone rtc_base con su reloj). Escribir la hora no se emula. */
static uint8_t bcd(int v) { return (uint8_t)(((v / 10) % 10) << 4 | (v % 10)); }
static uint8_t rtc_field(ws_t *w) {
    uint32_t t = w->rtc_base + (uint32_t)((uint64_t)w->rtc_frames * 100 / 7547);
    int32_t days = (int32_t)(t / 86400); uint32_t sod = t % 86400;
    /* dias desde 1970 -> fecha (algoritmo civil de H. Hinnant) */
    int32_t z = days + 719468, era = z / 146097;
    uint32_t doe = (uint32_t)(z - era * 146097), yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int32_t y = (int32_t)yoe + era * 400;
    uint32_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
    int d = (int)(doy - (153 * mp + 2) / 5 + 1), m = (int)(mp < 10 ? mp + 3 : mp - 9);
    if (m <= 2) y++;
    int field = w->rtc_idx;
    w->rtc_idx = (uint8_t)((w->rtc_idx + 1) % 7);
    switch (field) {
    case 0: return bcd(y - 2000);
    case 1: return bcd(m);
    case 2: return bcd(d);
    case 3: return (uint8_t)((days + 4) % 7);          /* 1/1/1970 fue jueves */
    case 4: return bcd((int)(sod / 3600));
    case 5: return bcd((int)(sod / 60 % 60));
    default: return bcd((int)(sod % 60));
    }
}

static uint8_t in8(ws_t *w, uint8_t p) {
    w->side++;                    /* los puertos cambian solos (linea, timers): un bucle que los lee no es de espera pura */
    switch (p) {
    case 0x02: return (uint8_t)w->line;
    case 0xB4: return w->irq_status;
    case 0xB5: {
        uint8_t sel = w->io[0xB5] & 0x70, n = 0;
        if (sel & 0x10) n |= (w->keys >> 4) & 0xF;
        if (sel & 0x20) n |= w->keys & 0xF;
        if (sel & 0x40) n |= ((w->keys >> 8) & 7) << 1;
        return sel | n;
    }
    case 0xBA: return w->ie_rd & 0xFF;
    case 0xBB: return w->ie_rd >> 8;
    case 0xBE: return 0x03 | (w->ie_prot ? 0x80 : 0);
    /* Puerto serie (cable link) sin nada conectado, como Mednafen: el bufer de envio siempre libre (bit 2) y nunca llega
     * nada (bit 0 a 0). Final Lap 2000 espera ese bit 2 tras el titulo para mandar un byte; sin el se quedaba en negro. */
    case 0xB3: return (w->io[0xB3] & 0xF0) | 0x04;
    /* DMA de sonido: origen y longitud se leen en vivo (avanzan y bajan a 0 al terminar). XI Little espera con
     * IN AX,0x4E hasta ver 0 antes de seguir; con el valor escrito se quedaba en el menu para siempre. */
    case 0x4A: return w->sd_live ? w->sd_src & 0xFF : w->io[p];
    case 0x4B: return w->sd_live ? (w->sd_src >> 8) & 0xFF : w->io[p];
    case 0x4C: return w->sd_live ? (w->sd_src >> 16) & 0x0F : w->io[p];
    case 0x4E: return w->sd_live ? w->sd_len & 0xFF : w->io[p];
    case 0x4F: return w->sd_live ? (w->sd_len >> 8) & 0xFF : w->io[p];
    case 0x50: return w->sd_live ? (w->sd_len >> 16) & 0x0F : w->io[p];
    case 0xC4: return w->ce_rd & 0xFF;
    case 0xC5: return w->ce_rd >> 8;
    case 0xC8: return w->ceep_bytes ? 0x03 : w->io[p];
    case 0xCA: return w->io[0xCA] | 0x80;                   /* RTC: siempre listo */
    case 0xCB: return w->io[0xCA] == 0x15 ? rtc_field(w) : (w->io[0xCB] | 0x80);
    case 0xA8: return w->hb_cnt & 0xFF;
    case 0xA9: return w->hb_cnt >> 8;
    case 0xAA: return w->vb_cnt & 0xFF;
    case 0xAB: return w->vb_cnt >> 8;
    default: return w->io[p];
    }
}

void ws_out(ws_t *w, uint8_t p, uint8_t v) {
#ifdef WS_TRACE
    fprintf(stderr, "OUT %02X <- %02X  (%04X:%04X)\n", p, v, w->c.sr[CS], w->c.ip);
#endif
    w->side++;
    switch (p) {
    case 0x60:
        w->io[p] = w->color ? v : (v & 0x0F);
        return;
    case 0xA0:
        w->io[p] = (w->io[p] & 0x86) | (v & 0x79) | 1; /* bit0 = boot ROM off, no se re-activa */
        return;
    case 0xA2:
        w->io[p] = v;
        if (v & 1) w->hb_cnt = w->io[0xA4] | (w->io[0xA5] << 8);
        if (v & 4) w->vb_cnt = w->io[0xA6] | (w->io[0xA7] << 8);
        return;
    case 0xA4: case 0xA5:
        w->io[p] = v; w->hb_cnt = w->io[0xA4] | (w->io[0xA5] << 8);
        /* El controlador de voz PCM de Bandai (Tonpusou, Digital Partner, Glocal Hexcite) arranca el temporizador de
         * HBlank escribiendo solo el periodo (A4/A5 = 1) y nunca toca A2, que el juego dejo a 0 al arrancar. Sin esto la
         * IRQ 7 no llega, el controlador no acaba la muestra y el juego espera su bandera para siempre (Tonpusou:
         * "Free"/"Ranking"/"Option" no hacian nada). Se arma con repeticion, como lo dejaria el controlador. */
        if (p == 0xA5) w->io[0xA2] |= 3;
        return;
    case 0xA6: case 0xA7:
        w->io[p] = v; w->vb_cnt = w->io[0xA6] | (w->io[0xA7] << 8); return;
    case 0x8E:
        w->io[p] = v; if (v & 8) w->lfsr = 0; return;
    case 0xB2:
        w->io[p] = v; w->irq_status &= v; return;
    case 0xB6:
        w->irq_status &= ~v; return;
    case 0x48: w->io[p] = v; if (v & 0x80) gdma_run(w); return;
    case 0x4A: case 0x4B: case 0x4C: case 0x4E: case 0x4F: case 0x50:
        w->io[p] = v; w->sd_live = 0; return;                /* escribir origen/longitud: se vuelve a leer lo escrito */
    case 0x52: w->io[p] = v; if (v & 0x80) sdma_start(w); return;
    case 0xBE: ie_ctl(w, v); return;
    case 0xC8: ce_ctl(w, v); return;
    case 0xCA: w->io[p] = v; if (v == 0x15) w->rtc_idx = 0; return;
    case 0xC0: case 0xC1:
        w->io[p] = v; remap(w); return;
    case 0xC2: case 0xC3:
        w->io[p] = v; remap_seg(w, p - 0xC0); return;
    default:
        w->io[p] = v;
    }
}

/* ---------------------------------------------------------------- CPU */

/* Registros de 8 bits: 0..3 = AL CL DL BL (byte bajo), 4..7 = AH CH DH BH (byte alto). Sin punteros: si se tomara la
 * direccion de c->r, el cpu_t local no podria vivir en registros. */
AI uint32_t get8(const cpu_t *c, int n) { uint16_t v = c->r[n & 3]; return (n & 4) ? v >> 8 : v & 0xFF; }
AI void set8(cpu_t *c, int n, uint32_t v) {
    uint16_t *r = &c->r[n & 3];
    *r = (n & 4) ? (uint16_t)((*r & 0x00FF) | ((v & 0xFF) << 8)) : (uint16_t)((*r & 0xFF00) | (v & 0xFF));
}

AI uint16_t getf(ws_t *w, cpu_t *c) {
    return 0xF002 | c->cf | (c->pf << 2) | (c->af << 4) | (c->zf << 6) | (c->sf << 7) |
           (c->tf << 8) | (c->iff << 9) | (c->df << 10) | (c->of << 11);
}
AI void setf(ws_t *w, cpu_t *c, uint16_t f) {
    c->cf = f & 1; c->pf = (f >> 2) & 1; c->af = (f >> 4) & 1; c->zf = (f >> 6) & 1;
    c->sf = (f >> 7) & 1; c->tf = (f >> 8) & 1; c->iff = (f >> 9) & 1;
    c->df = (f >> 10) & 1; c->of = (f >> 11) & 1;
}

AI uint8_t fetch8(ws_t *w, cpu_t *c) { return rd8(w, phys(w, c, CS, c->ip++)); }
AI uint16_t fetch16(ws_t *w, cpu_t *c) { uint16_t l = fetch8(w, c); return l | (fetch8(w, c) << 8); }

AI void push(ws_t *w, cpu_t *c, uint16_t v) { c->r[SP] -= 2; wr16s(w, c, SS, c->r[SP], v); }
AI uint16_t pop(ws_t *w, cpu_t *c) { uint16_t v = rd16s(w, c, SS, c->r[SP]); c->r[SP] += 2; return v; }

/* Bucle de espera con contador, tipico para sembrar numeros aleatorios mientras se espera al vblank (Riviera):
 *     INC/DEC word|byte [d1]      (FF/FE con modrm 06, direccion fija, prefijo de segmento opcional)
 *     TEST|CMP byte|word [d2],imm (F6/0, F7/0, 80/7, 81/7, 83/7, direccion fija)
 *     Jcc al principio del bucle
 * Con registros y flags iguales en dos vueltas seguidas y solo ds bytes escritos (los del contador), cada vuelta es
 * identica salvo por el contador: TEST/CMP pisan los seis flags que deja INC y [d2] no se solapa con el contador, asi
 * que este no influye en nada. Se descuentan las vueltas enteras que caben en la linea y se suman al contador: mismo
 * estado que ejecutandolas (las IRQ y el DMA solo actuan entre lineas). */
AI void counter_loop(ws_t *w, cpu_t *c, int ds, int p) {
    const uint32_t cs4 = (uint32_t)c->sr[CS] << 4;
    const uint16_t ip = c->ip;
#define CB(i) rd8(w, (cs4 + (uint16_t)(ip + (i))) & 0xFFFFF)
    int i = 0, seg1 = DS, seg2 = DS, b = CB(0);
    switch (b) { case 0x26: seg1 = ES; break; case 0x2E: seg1 = CS; break; case 0x36: seg1 = SS; break; case 0x3E: seg1 = DS; break; default: i = -1; }
    i++;
    b = CB(i);
    if (b != 0xFF && b != 0xFE) return;
    int w1 = b == 0xFF ? 2 : 1;
    int m = CB(i + 1);
    if ((m & 0xC7) != 0x06 || ((m >> 3) & 7) > 1) return;
    int dec = (m >> 3) & 7;
    uint16_t d1 = (uint16_t)(CB(i + 2) | (CB(i + 3) << 8));
    i += 4;
    if (ds != w1 || (w1 == 2 && d1 == 0xFFFF)) return;
    b = CB(i);
    switch (b) { case 0x26: seg2 = ES; i++; break; case 0x2E: seg2 = CS; i++; break; case 0x36: seg2 = SS; i++; break; case 0x3E: seg2 = DS; i++; break; default: break; }
    int op2 = CB(i), m2 = CB(i + 1), r2 = (m2 >> 3) & 7, w2, imm;
    if ((m2 & 0xC7) != 0x06) return;
    switch (op2) {
    case 0xF6: if (r2) return; w2 = 1; imm = 1; break;
    case 0xF7: if (r2) return; w2 = 2; imm = 2; break;
    case 0x80: if (r2 != 7) return; w2 = 1; imm = 1; break;
    case 0x81: if (r2 != 7) return; w2 = 2; imm = 2; break;
    case 0x83: if (r2 != 7) return; w2 = 2; imm = 1; break;
    default: return;
    }
    uint16_t d2 = (uint16_t)(CB(i + 2) | (CB(i + 3) << 8));
    i += 4 + imm;
    int jcc = CB(i);
    if ((jcc & 0xF0) != 0x70 || (uint16_t)(ip + i + 2 + (int8_t)CB(i + 1)) != ip) return;
#undef CB
    /* direcciones lineales de 20 bits; el contador no puede tocar lo que se compara */
    uint32_t a1 = (((uint32_t)c->sr[seg1] << 4) + d1) & 0xFFFFF, a2 = (((uint32_t)c->sr[seg2] << 4) + d2) & 0xFFFFF;
    if (w2 == 2 && d2 == 0xFFFF) return;
    if (a1 < a2 + (uint32_t)w2 && a2 < a1 + (uint32_t)w1) return;
    if ((a1 & 0xFFFF) + (uint32_t)w1 > 0x10000) return;           /* contador partido entre dos bancos */
    int k = (c->cyc - 1) / p;
    if (k <= 0) return;
    uint32_t sg = (a1 >> 16) & 15;
    if (sg < 2) {                                                 /* RAM o SRAM (en ROM las escrituras no hacen nada) */
        w->save_wr += sg;
        uint8_t *q = w->segp[sg] + (a1 & 0xFFFF);
        uint32_t v = w1 == 2 ? (uint32_t)(q[0] | (q[1] << 8)) : q[0];
        v = dec ? v - (uint32_t)k : v + (uint32_t)k;
        q[0] = v & 0xFF;
        if (w1 == 2) q[1] = (v >> 8) & 0xFF;
        uint8_t mk = (uint8_t)(!sg * 7);
        w->dpage[(a1 >> 8) & 255] |= mk;
        w->dpage[((a1 + w1 - 1) >> 8) & 255] |= mk;
    }
    w->side += (uint32_t)(k * ds);
    c->cyc -= k * p;
}

/* Bucle de espera (exacto): en cada salto hacia atras se guarda el estado. Si se vuelve al mismo destino en la
 * misma linea, sin ningun efecto entremedias (escritura, IN/OUT, interrupcion) y con registros y flags identicos,
 * el estado es periodico con periodo P ciclos: se descuentan de golpe todas las vueltas enteras que caben en lo que
 * queda de linea. La ejecucion resultante es la misma que sin el atajo (mismas IRQ, mismo punto de la vuelta). */
AI void idle_check(ws_t *w, cpu_t *c) {
    /* Fase barata: si cambia el destino, hubo efectos o cambio de linea, solo se apunta y se desarma. La instantanea
     * completa se toma al repetir sin efectos y se compara en la vuelta siguiente: el atajo llega una vuelta mas tarde
     * que comparando siempre, pero como descuenta vueltas enteras la ejecucion resultante es la misma.
     * (Comparaciones campo a campo: memcmp/memcpy tomarian la direccion del cpu_t local.) */
    uint32_t ds = w->side - w->il_side;               /* escrituras desde la vuelta anterior (2 = un INC de 16 bits) */
    if (c->ip != w->il_ip || ds > 2 || w->line != w->il_line || c->sr[CS] != w->il_cs) {
        w->il_ip = c->ip; w->il_side = w->side; w->il_line = w->line; w->il_cs = c->sr[CS]; w->il_armed = 0;
        return;
    }
    uint16_t f = getf(w, c);
    if (w->il_armed && f == w->il_f) {
        int same = 1;
        for (int i = 0; i < 8; i++) same &= c->r[i] == w->il_r[i];
        for (int i = 0; i < 4; i++) same &= c->sr[i] == w->il_sr[i];
        int p = w->il_cyc - c->cyc;
        if (same && p > 0 && c->cyc > p) {
            if (!ds) c->cyc -= ((c->cyc - 1) / p) * p;     /* bucle sin efectos: periodico */
            else counter_loop(w, c, (int)ds, p);         /* solo escribe un contador: si el patron encaja, tambien */
        }
    }
    w->il_side = w->side;
    w->il_f = f;
    for (int i = 0; i < 8; i++) w->il_r[i] = c->r[i];
    for (int i = 0; i < 4; i++) w->il_sr[i] = c->sr[i];
    w->il_cyc = c->cyc;
    w->il_armed = 1;
}

AI void int_call(ws_t *w, cpu_t *c, int vec) {
    w->side++;
    push(w, c, getf(w, c)); push(w, c, c->sr[CS]); push(w, c, c->ip);
    c->iff = 0; c->tf = 0;
    c->ip = rd16p(w, vec * 4);
    c->sr[CS] = rd16p(w, vec * 4 + 2);
}

AI void szp(ws_t *w, cpu_t *c, uint32_t v, int wide) {
    c->zf = (v & (wide ? 0xFFFF : 0xFF)) == 0;
    c->sf = (v >> (wide ? 15 : 7)) & 1;
    c->pf = par8[v & 0xFF];       /* tabla: en SH4 __builtin_parity es una llamada a libgcc */
}

AI uint32_t alu(ws_t *w, cpu_t *c, int op, uint32_t a, uint32_t b, int wide) {
    uint32_t mask = wide ? 0xFFFF : 0xFF, sign = wide ? 0x8000 : 0x80, r;
    uint32_t cin = (op == 2 || op == 3) ? c->cf : 0;
    switch (op) {
    case 0: case 2:
        r = a + b + cin;
        c->cf = r > mask; c->af = ((a ^ b ^ r) & 0x10) != 0;
        c->of = ((a ^ r) & (b ^ r) & sign) != 0;
        break;
    case 3: case 5: case 7:
        r = a - b - cin;
        c->cf = a < b + cin; c->af = ((a ^ b ^ r) & 0x10) != 0;
        c->of = ((a ^ b) & (a ^ r) & sign) != 0;
        break;
    case 1: r = a | b; c->cf = c->of = c->af = 0; break;
    case 4: r = a & b; c->cf = c->of = c->af = 0; break;
    default: r = a ^ b; c->cf = c->of = c->af = 0; break;
    }
    r &= mask;
    szp(w, c, r, wide);
    return r;
}

AI uint32_t shiftop(ws_t *w, cpu_t *c, int op, uint32_t v, int cnt, int wide) {
    uint32_t mask = wide ? 0xFFFF : 0xFF, sign = wide ? 0x8000 : 0x80, orig = v, k;
    cnt &= 0x1F;
    if (!cnt) return v;
    for (int i = 0; i < cnt; i++) {
        switch (op) {
        case 0: k = (v & sign) != 0; v = ((v << 1) | k) & mask; c->cf = k; break;
        case 1: k = v & 1; v = (v >> 1) | (k ? sign : 0); c->cf = k; break;
        case 2: k = (v & sign) != 0; v = ((v << 1) | c->cf) & mask; c->cf = k; break;
        case 3: k = v & 1; v = (v >> 1) | (c->cf ? sign : 0); c->cf = k; break;
        case 4: case 6: c->cf = (v & sign) != 0; v = (v << 1) & mask; break;
        case 5: c->cf = v & 1; v >>= 1; break;
        default: c->cf = v & 1; v = (v >> 1) | (v & sign); break;
        }
    }
    switch (op) {
    case 0: case 2: case 4: case 6: c->of = ((v & sign) != 0) ^ c->cf; break;
    case 1: case 3: c->of = ((v & sign) != 0) ^ ((v & (sign >> 1)) != 0); break;
    case 5: c->of = (orig & sign) != 0; break;
    default: c->of = 0; break;
    }
    if (op >= 4) { szp(w, c, v, wide); c->af = 0; }
    return v;
}

AI void modrm(ws_t *w, cpu_t *c) {
    uint8_t m = fetch8(w, c);
    c->mod = m >> 6; c->reg = (m >> 3) & 7; c->rm = m & 7;
    if (c->mod == 3) return;
    uint16_t off = 0; int seg = DS;
    switch (c->rm) {
    case 0: off = c->r[BX] + c->r[SI]; break;
    case 1: off = c->r[BX] + c->r[DI]; break;
    case 2: off = c->r[BP] + c->r[SI]; seg = SS; break;
    case 3: off = c->r[BP] + c->r[DI]; seg = SS; break;
    case 4: off = c->r[SI]; break;
    case 5: off = c->r[DI]; break;
    case 6: if (c->mod == 0) off = fetch16(w, c); else { off = c->r[BP]; seg = SS; } break;
    default: off = c->r[BX]; break;
    }
    if (c->mod == 1) off += (int8_t)fetch8(w, c);
    else if (c->mod == 2) off += fetch16(w, c);
    c->ea = off;
    c->easeg = c->ovr >= 0 ? c->ovr : seg;
    c->cyc -= 1;
}

AI uint32_t rm_get(ws_t *w, cpu_t *c, int wide) {
    if (c->mod == 3) return wide ? c->r[c->rm] : get8(c, c->rm);
    return wide ? rd16s(w, c, c->easeg, c->ea) : rd8(w, phys(w, c, c->easeg, c->ea));
}
AI void rm_set(ws_t *w, cpu_t *c, int wide, uint32_t v) {
    if (c->mod == 3) { if (wide) c->r[c->rm] = v; else set8(c, c->rm, v); }
    else if (wide) wr16s(w, c, c->easeg, c->ea, v);
    else wr8(w, phys(w, c, c->easeg, c->ea), v);
}
AI uint32_t reg_get(ws_t *w, cpu_t *c, int wide) { return wide ? c->r[c->reg] : get8(c, c->reg); }
AI void reg_set(ws_t *w, cpu_t *c, int wide, uint32_t v) {
    if (wide) c->r[c->reg] = v; else set8(c, c->reg, v);
}

AI int cond(ws_t *w, cpu_t *c, int cc) {
    int r;
    (void)w;
    switch (cc >> 1) {
    case 0: r = c->of; break;
    case 1: r = c->cf; break;
    case 2: r = c->zf; break;
    case 3: r = c->cf | c->zf; break;
    case 4: r = c->sf; break;
    case 5: r = c->pf; break;
    case 6: r = c->sf != c->of; break;
    default: r = c->zf | (c->sf != c->of); break;
    }
    return (cc & 1) ? !r : r;
}

AI void do_mul(ws_t *w, cpu_t *c, int wide, int sgn, uint32_t src) {
    if (!wide) {
        int32_t r = sgn ? (int32_t)(int8_t)c->r[AX] * (int8_t)src : (int32_t)((c->r[AX] & 0xFF) * (src & 0xFF));
        c->r[AX] = r & 0xFFFF;
        c->cf = c->of = sgn ? (r != (int8_t)r) : ((r >> 8) != 0);
    } else {
        int64_t r = sgn ? (int64_t)(int16_t)c->r[AX] * (int16_t)src : (int64_t)c->r[AX] * (src & 0xFFFF);
        c->r[AX] = r & 0xFFFF; c->r[DX] = (r >> 16) & 0xFFFF;
        c->cf = c->of = sgn ? (r != (int16_t)r) : ((r >> 16) != 0);
    }
    c->cyc -= 4;
}

AI void do_div(ws_t *w, cpu_t *c, int wide, int sgn, uint32_t src) {
    c->cyc -= 12;
    if (!wide) {
        if (!(src & 0xFF)) { int_call(w, c, 0); return; }
        if (sgn) {
            int32_t n = (int16_t)c->r[AX], d = (int8_t)src, q = n / d, rem = n % d;
            if (q > 127 || q < -127) { int_call(w, c, 0); return; }
            c->r[AX] = ((rem & 0xFF) << 8) | (q & 0xFF);
        } else {
            uint32_t n = c->r[AX], d = src & 0xFF, q = n / d;
            if (q > 0xFF) { int_call(w, c, 0); return; }
            c->r[AX] = ((n % d) << 8) | q;
        }
    } else {
        if (!(src & 0xFFFF)) { int_call(w, c, 0); return; }
        if (sgn) {
            int32_t n = (int32_t)(((uint32_t)c->r[DX] << 16) | c->r[AX]), d = (int16_t)src;
            if (n == INT32_MIN && d == -1) { int_call(w, c, 0); return; }
            int32_t q = n / d, rem = n % d;
            if (q > 32767 || q < -32767) { int_call(w, c, 0); return; }
            c->r[AX] = q & 0xFFFF; c->r[DX] = rem & 0xFFFF;
        } else {
            uint32_t n = ((uint32_t)c->r[DX] << 16) | c->r[AX], d = src & 0xFFFF, q = n / d;
            if (q > 0xFFFF) { int_call(w, c, 0); return; }
            c->r[AX] = q; c->r[DX] = n % d;
        }
    }
}

AI void do_string(ws_t *w, cpu_t *c, int op, int rep) {
    int wide = op & 1, sz = wide ? 2 : 1;
    int step = c->df ? -sz : sz;
    int srcseg = c->ovr >= 0 ? c->ovr : DS;
    int base = op & 0xFE;
    for (;;) {
        if (rep && c->r[CX] == 0) break;
        switch (base) {
        case 0xA4: /* MOVS */
            if (wide) wr16s(w, c, ES, c->r[DI], rd16s(w, c, srcseg, c->r[SI]));
            else wr8(w, phys(w, c, ES, c->r[DI]), rd8(w, phys(w, c, srcseg, c->r[SI])));
            c->r[SI] += step; c->r[DI] += step; break;
        case 0xA6: { /* CMPS */
            uint32_t a = wide ? rd16s(w, c, srcseg, c->r[SI]) : rd8(w, phys(w, c, srcseg, c->r[SI]));
            uint32_t b = wide ? rd16s(w, c, ES, c->r[DI]) : rd8(w, phys(w, c, ES, c->r[DI]));
            alu(w, c, 7, a, b, wide);
            c->r[SI] += step; c->r[DI] += step; break; }
        case 0xAA: /* STOS */
            if (wide) wr16s(w, c, ES, c->r[DI], c->r[AX]);
            else wr8(w, phys(w, c, ES, c->r[DI]), c->r[AX] & 0xFF);
            c->r[DI] += step; break;
        case 0xAC: /* LODS */
            if (wide) c->r[AX] = rd16s(w, c, srcseg, c->r[SI]);
            else set8(c, 0, rd8(w, phys(w, c, srcseg, c->r[SI])));
            c->r[SI] += step; break;
        case 0x6C: { /* INS: ES:[DI] <- puerto DX */
            uint8_t p = c->r[DX];
            if (wide) wr16s(w, c, ES, c->r[DI], in8(w, p) | (in8(w, (uint8_t)(p + 1)) << 8));
            else wr8(w, phys(w, c, ES, c->r[DI]), in8(w, p));
            c->r[DI] += step; break; }
        case 0x6E: { /* OUTS: puerto DX <- seg:[SI] (Cho Denki Card Battle carga asi las paletas) */
            uint8_t p = c->r[DX];
            if (wide) { uint16_t v = rd16s(w, c, srcseg, c->r[SI]); ws_out(w, p, v & 0xFF); ws_out(w, (uint8_t)(p + 1), v >> 8); }
            else ws_out(w, p, rd8(w, phys(w, c, srcseg, c->r[SI])));
            c->r[SI] += step; break; }
        default: { /* SCAS */
            uint32_t b = wide ? rd16s(w, c, ES, c->r[DI]) : rd8(w, phys(w, c, ES, c->r[DI]));
            alu(w, c, 7, wide ? c->r[AX] : (c->r[AX] & 0xFF), b, wide);
            c->r[DI] += step; break; }
        }
        c->cyc -= 2;
        if (!rep) break;
        c->r[CX]--;
        if (base == 0xA6 || base == 0xAE) {
            if (rep == 1 && !c->zf) break;   /* REPZ */
            if (rep == 2 && c->zf) break;    /* REPNZ */
        }
    }
}

/* OUT desde la CPU. La V30MZ lleva varios bytes de codigo precargados: si un OUT a C0/C2/C3 cambia el banco del
 * segmento que se esta ejecutando, la instruccion siguiente aun sale del banco viejo. Meitantei Conan - Nishi no
 * Meitantei arranca con OUT C0 y, justo detras, JMP 2000:0000, que solo existe en el banco de partida. */
AI void out_cpu(ws_t *w, cpu_t *c, uint8_t p, uint8_t v) {
    if (__builtin_expect((p & 0xFC) == 0xC0, 0)) {
        uint32_t s = ((((uint32_t)c->sr[CS] << 4) + c->ip) >> 16) & 15;
        uint8_t *old = w->segp[s];
        ws_out(w, p, v);
        if (s >= 2 && w->segp[s] != old) { w->pf_seg = (uint8_t)s; w->pf_new = w->segp[s]; w->segp[s] = old; w->pf_delay = 2; }
        return;
    }
    ws_out(w, p, v);
}

#ifdef WS_OPHIST
uint64_t ws_ophist[256];
#endif
AI void cpu_step(ws_t *w, cpu_t *c) {
    int rep = 0;
    uint8_t op;
#ifdef WS_PROFILE
    w->icount++;
#endif
    c->ovr = -1;
    c->cyc -= 2;
#ifdef WS_TRACE
    { static int n; if (n < WS_TRACE) { fprintf(stderr, "%04X:%04X %02X AX=%04X BX=%04X CX=%04X DX=%04X SP=%04X\n", c->sr[CS], c->ip, rd8(w, phys(w, c, CS, c->ip)), c->r[AX], c->r[BX], c->r[CX], c->r[DX], c->r[SP]); n++; } }
#endif
    op = fetch8(w, c);
    while (__builtin_expect(opclass[op] & 1, 0)) {   /* prefijos: una consulta de tabla en vez de 7 comparaciones */
        switch (op) {
        case 0x26: c->ovr = ES; break;
        case 0x2E: c->ovr = CS; break;
        case 0x36: c->ovr = SS; break;
        case 0x3E: c->ovr = DS; break;
        case 0xF2: rep = 2; break;
        case 0xF3: rep = 1; break;
        default: break;                               /* 0xF0 LOCK */
        }
        op = fetch8(w, c);
    }
#ifdef WS_OPHIST
    { extern uint64_t ws_ophist[256]; ws_ophist[op]++; }
#endif
#ifdef WS_IPHIST
    { extern uint32_t ws_iphist[1 << 20]; ws_iphist[(((uint32_t)c->sr[CS] << 4) + c->ip - 1) & 0xFFFFF]++; }
#endif

    /* Grupo ALU 0x00-0x3F (formas 0-5): un caso por opcode con la operacion y el ancho constantes, asi alu() se
     * reduce a lo justo (sin switch interno ni calculo de acarreo de entrada donde no hace falta). */
#define ALU_CASES(A) \
    case (A) * 8 + 0: { modrm(w, c); uint32_t r = alu(w, c, A, rm_get(w, c, 0), reg_get(w, c, 0), 0); if ((A) != 7) rm_set(w, c, 0, r); break; } \
    case (A) * 8 + 1: { modrm(w, c); uint32_t r = alu(w, c, A, rm_get(w, c, 1), reg_get(w, c, 1), 1); if ((A) != 7) rm_set(w, c, 1, r); break; } \
    case (A) * 8 + 2: { modrm(w, c); uint32_t r = alu(w, c, A, reg_get(w, c, 0), rm_get(w, c, 0), 0); if ((A) != 7) reg_set(w, c, 0, r); break; } \
    case (A) * 8 + 3: { modrm(w, c); uint32_t r = alu(w, c, A, reg_get(w, c, 1), rm_get(w, c, 1), 1); if ((A) != 7) reg_set(w, c, 1, r); break; } \
    case (A) * 8 + 4: { uint32_t r = alu(w, c, A, c->r[AX] & 0xFF, fetch8(w, c), 0); if ((A) != 7) set8(c, 0, r); break; } \
    case (A) * 8 + 5: { uint32_t r = alu(w, c, A, c->r[AX], fetch16(w, c), 1); if ((A) != 7) c->r[AX] = (uint16_t)r; break; }
/* operacion de ALU elegida en ejecucion (grupo 0x80-0x83: campo reg del modrm) -> 8 llamadas con operacion constante */
#define ALU_DYN(OPV, X, Y, WIDE, R) do { switch (OPV) { \
    case 0: R = alu(w, c, 0, X, Y, WIDE); break; case 1: R = alu(w, c, 1, X, Y, WIDE); break; \
    case 2: R = alu(w, c, 2, X, Y, WIDE); break; case 3: R = alu(w, c, 3, X, Y, WIDE); break; \
    case 4: R = alu(w, c, 4, X, Y, WIDE); break; case 5: R = alu(w, c, 5, X, Y, WIDE); break; \
    case 6: R = alu(w, c, 6, X, Y, WIDE); break; default: R = alu(w, c, 7, X, Y, WIDE); break; } } while (0)

    switch (op) {
    ALU_CASES(0) ALU_CASES(1) ALU_CASES(2) ALU_CASES(3) ALU_CASES(4) ALU_CASES(5) ALU_CASES(6) ALU_CASES(7)
    case 0x06: push(w, c, c->sr[ES]); break;
    case 0x0E: push(w, c, c->sr[CS]); break;
    case 0x16: push(w, c, c->sr[SS]); break;
    case 0x1E: push(w, c, c->sr[DS]); break;
    case 0x07: c->sr[ES] = pop(w, c); break;
    case 0x17: c->sr[SS] = pop(w, c); break;
    case 0x1F: c->sr[DS] = pop(w, c); break;
    case 0x0F: break; /* extension V30 no usada en WS */
    case 0x27: { /* DAA */
        uint8_t al = c->r[AX] & 0xFF, old = al; int oc = c->cf;
        c->cf = 0;
        if ((al & 0xF) > 9 || c->af) { c->cf = oc | (al > 0xF9); al += 6; c->af = 1; } else c->af = 0;
        if (old > 0x99 || oc) { al += 0x60; c->cf = 1; } else c->cf = 0;
        set8(c, 0, al); szp(w, c, al, 0); break; }
    case 0x2F: { /* DAS */
        uint8_t al = c->r[AX] & 0xFF, old = al; int oc = c->cf;
        c->cf = 0;
        if ((al & 0xF) > 9 || c->af) { c->cf = oc | (al < 6); al -= 6; c->af = 1; } else c->af = 0;
        if (old > 0x99 || oc) { al -= 0x60; c->cf = 1; }
        set8(c, 0, al); szp(w, c, al, 0); break; }
    case 0x37: /* AAA */
        if ((c->r[AX] & 0xF) > 9 || c->af) { c->r[AX] += 0x106; c->af = c->cf = 1; } else c->af = c->cf = 0;
        c->r[AX] &= 0xFF0F; break;
    case 0x3F: /* AAS */
        if ((c->r[AX] & 0xF) > 9 || c->af) { c->r[AX] -= 6; c->r[AX] = (c->r[AX] & 0xFF) | (((c->r[AX] >> 8) - 1) << 8); c->af = c->cf = 1; }
        else c->af = c->cf = 0;
        c->r[AX] &= 0xFF0F; break;
    case 0x40: case 0x41: case 0x42: case 0x43: case 0x44: case 0x45: case 0x46: case 0x47: {
        int k = c->cf; c->r[op & 7] = alu(w, c, 0, c->r[op & 7], 1, 1); c->cf = k; break; }
    case 0x48: case 0x49: case 0x4A: case 0x4B: case 0x4C: case 0x4D: case 0x4E: case 0x4F: {
        int k = c->cf; c->r[op & 7] = alu(w, c, 5, c->r[op & 7], 1, 1); c->cf = k; break; }
    case 0x50: case 0x51: case 0x52: case 0x53: case 0x55: case 0x56: case 0x57: push(w, c, c->r[op & 7]); break;
    case 0x54: push(w, c, c->r[SP] - 2); break; /* 186+: empuja SP ya decrementado */
    case 0x58: case 0x59: case 0x5A: case 0x5B: case 0x5C: case 0x5D: case 0x5E: case 0x5F: c->r[op & 7] = pop(w, c); break;
    case 0x60: { uint16_t sp = c->r[SP]; push(w, c, c->r[AX]); push(w, c, c->r[CX]); push(w, c, c->r[DX]); push(w, c, c->r[BX]);
        push(w, c, sp); push(w, c, c->r[BP]); push(w, c, c->r[SI]); push(w, c, c->r[DI]); break; }
    case 0x61: c->r[DI] = pop(w, c); c->r[SI] = pop(w, c); c->r[BP] = pop(w, c); pop(w, c);
        c->r[BX] = pop(w, c); c->r[DX] = pop(w, c); c->r[CX] = pop(w, c); c->r[AX] = pop(w, c); break;
    case 0x62: modrm(w, c); break; /* BOUND: ignorado */
    case 0x68: push(w, c, fetch16(w, c)); break;
    case 0x6A: push(w, c, (int16_t)(int8_t)fetch8(w, c)); break;
    case 0x69: case 0x6B: {
        modrm(w, c); int32_t s = (int16_t)rm_get(w, c, 1);
        int32_t i = op == 0x69 ? (int16_t)fetch16(w, c) : (int8_t)fetch8(w, c);
        int32_t r = s * i; c->r[c->reg] = r & 0xFFFF; c->cf = c->of = (r != (int16_t)r); c->cyc -= 3; break; }
    case 0x6C: case 0x6D: do_string(w, c, op, rep); break;                    /* INS */
    case 0x6E: case 0x6F: do_string(w, c, op, rep); c->chk = 1; break;      /* OUTS: como OUT, puede cambiar IRQ/DMA */
    /* saltos condicionales: un caso por condicion (la condicion constante se reduce a leer uno o dos flags) */
#define JCC(N) case 0x70 + (N): { int8_t d = fetch8(w, c); \
        if (cond(w, c, N)) { c->ip += d; c->cyc -= 3; if (d < 0) idle_check(w, c); } break; }
    JCC(0) JCC(1) JCC(2) JCC(3) JCC(4) JCC(5) JCC(6) JCC(7)
    JCC(8) JCC(9) JCC(10) JCC(11) JCC(12) JCC(13) JCC(14) JCC(15)
    case 0x80: case 0x82: { modrm(w, c); uint32_t x = rm_get(w, c, 0), y = fetch8(w, c), r;
        ALU_DYN(c->reg, x, y, 0, r); if (c->reg != 7) rm_set(w, c, 0, r); break; }
    case 0x81: { modrm(w, c); uint32_t x = rm_get(w, c, 1), y = fetch16(w, c), r;
        ALU_DYN(c->reg, x, y, 1, r); if (c->reg != 7) rm_set(w, c, 1, r); break; }
    case 0x83: { modrm(w, c); uint32_t x = rm_get(w, c, 1), y = (uint16_t)(int16_t)(int8_t)fetch8(w, c), r;
        ALU_DYN(c->reg, x, y, 1, r); if (c->reg != 7) rm_set(w, c, 1, r); break; }
    /* ancho constante en los mov y test mas usados (un caso por opcode) */
    case 0x84: { modrm(w, c); alu(w, c, 4, rm_get(w, c, 0), reg_get(w, c, 0), 0); break; }
    case 0x85: { modrm(w, c); alu(w, c, 4, rm_get(w, c, 1), reg_get(w, c, 1), 1); break; }
    case 0x86: case 0x87: { int wide = op & 1; modrm(w, c); uint32_t a = rm_get(w, c, wide), b = reg_get(w, c, wide);
        rm_set(w, c, wide, b); reg_set(w, c, wide, a); break; }
    case 0x88: { modrm(w, c); rm_set(w, c, 0, reg_get(w, c, 0)); break; }
    case 0x89: { modrm(w, c); rm_set(w, c, 1, reg_get(w, c, 1)); break; }
    case 0x8A: { modrm(w, c); reg_set(w, c, 0, rm_get(w, c, 0)); break; }
    case 0x8B: { modrm(w, c); reg_set(w, c, 1, rm_get(w, c, 1)); break; }
    case 0x8C: modrm(w, c); rm_set(w, c, 1, c->sr[c->reg & 3]); break;
    case 0x8D: modrm(w, c); c->r[c->reg] = c->ea; break;
    case 0x8E: modrm(w, c); c->sr[c->reg & 3] = rm_get(w, c, 1); break;
    case 0x8F: { uint16_t v = pop(w, c); modrm(w, c); rm_set(w, c, 1, v); break; }
    case 0x90: break;
    case 0x91: case 0x92: case 0x93: case 0x94: case 0x95: case 0x96: case 0x97: {
        uint16_t t = c->r[AX]; c->r[AX] = c->r[op & 7]; c->r[op & 7] = t; break; }
    case 0x98: c->r[AX] = (int16_t)(int8_t)(c->r[AX] & 0xFF); break;
    case 0x99: c->r[DX] = (c->r[AX] & 0x8000) ? 0xFFFF : 0; break;
    case 0x9A: { uint16_t o = fetch16(w, c), s = fetch16(w, c); push(w, c, c->sr[CS]); push(w, c, c->ip);
        c->ip = o; c->sr[CS] = s; c->cyc -= 4; break; }
    case 0x9B: break;
    case 0x9C: push(w, c, getf(w, c)); break;
    case 0x9D: setf(w, c, pop(w, c)); c->chk = 1; break;
    case 0x9E: { uint8_t f = c->r[AX] >> 8; c->cf = f & 1; c->pf = (f >> 2) & 1; c->af = (f >> 4) & 1;
        c->zf = (f >> 6) & 1; c->sf = (f >> 7) & 1; break; }
    case 0x9F: c->r[AX] = (c->r[AX] & 0xFF) | ((getf(w, c) & 0xFF) << 8); break;
    case 0xA0: { uint16_t o = fetch16(w, c); set8(c, 0, rd8(w, phys(w, c, c->ovr >= 0 ? c->ovr : DS, o))); break; }
    case 0xA1: { uint16_t o = fetch16(w, c); c->r[AX] = rd16s(w, c, c->ovr >= 0 ? c->ovr : DS, o); break; }
    case 0xA2: { uint16_t o = fetch16(w, c); wr8(w, phys(w, c, c->ovr >= 0 ? c->ovr : DS, o), c->r[AX] & 0xFF); break; }
    case 0xA3: { uint16_t o = fetch16(w, c); wr16s(w, c, c->ovr >= 0 ? c->ovr : DS, o, c->r[AX]); break; }
    case 0xA4: case 0xA5: case 0xA6: case 0xA7:
    case 0xAA: case 0xAB: case 0xAC: case 0xAD: case 0xAE: case 0xAF: do_string(w, c, op, rep); break;
    case 0xA8: alu(w, c, 4, c->r[AX] & 0xFF, fetch8(w, c), 0); break;
    case 0xA9: alu(w, c, 4, c->r[AX], fetch16(w, c), 1); break;
    case 0xB0: case 0xB1: case 0xB2: case 0xB3: case 0xB4: case 0xB5: case 0xB6: case 0xB7: set8(c, op & 7, fetch8(w, c)); break;
    case 0xB8: case 0xB9: case 0xBA: case 0xBB: case 0xBC: case 0xBD: case 0xBE: case 0xBF: c->r[op & 7] = fetch16(w, c); break;
    case 0xC0: case 0xC1: case 0xD0: case 0xD1: case 0xD2: case 0xD3: {
        int wide = op & 1; modrm(w, c);
        uint32_t v = rm_get(w, c, wide);
        int cnt = (op <= 0xC1) ? fetch8(w, c) : (op & 2) ? (c->r[CX] & 0xFF) : 1;
        uint32_t r;
        /* operacion constante en cada rama: el bucle de shiftop pierde su switch interno */
        switch (c->reg) {
        case 0: r = shiftop(w, c, 0, v, cnt, wide); break;
        case 1: r = shiftop(w, c, 1, v, cnt, wide); break;
        case 2: r = shiftop(w, c, 2, v, cnt, wide); break;
        case 3: r = shiftop(w, c, 3, v, cnt, wide); break;
        case 4: r = shiftop(w, c, 4, v, cnt, wide); break;
        case 5: r = shiftop(w, c, 5, v, cnt, wide); break;
        case 6: r = shiftop(w, c, 6, v, cnt, wide); break;
        default: r = shiftop(w, c, 7, v, cnt, wide); break;
        }
        rm_set(w, c, wide, r);
        c->cyc -= cnt & 0x1F; break; }
    case 0xC2: { uint16_t n = fetch16(w, c); c->ip = pop(w, c); c->r[SP] += n; c->cyc -= 3; break; }
    case 0xC3: c->ip = pop(w, c); c->cyc -= 3; break;
    case 0xC4: case 0xC5: { modrm(w, c); c->r[c->reg] = rd16s(w, c, c->easeg, c->ea);
        c->sr[op == 0xC4 ? ES : DS] = rd16s(w, c, c->easeg, c->ea + 2); break; }
    case 0xC6: case 0xC7: { int wide = op & 1; modrm(w, c); rm_set(w, c, wide, wide ? fetch16(w, c) : fetch8(w, c)); break; }
    case 0xC8: { uint16_t sz = fetch16(w, c); int lvl = fetch8(w, c) & 31;
        push(w, c, c->r[BP]); uint16_t fp = c->r[SP];
        for (int i = 1; i < lvl; i++) { c->r[BP] -= 2; push(w, c, rd16s(w, c, SS, c->r[BP])); }
        if (lvl) push(w, c, fp);
        c->r[BP] = fp; c->r[SP] -= sz; break; }
    case 0xC9: c->r[SP] = c->r[BP]; c->r[BP] = pop(w, c); break;
    case 0xCA: { uint16_t n = fetch16(w, c); c->ip = pop(w, c); c->sr[CS] = pop(w, c); c->r[SP] += n; c->cyc -= 4; break; }
    case 0xCB: c->ip = pop(w, c); c->sr[CS] = pop(w, c); c->cyc -= 4; break;
    case 0xCC: int_call(w, c, 3); break;
    case 0xCD: int_call(w, c, fetch8(w, c)); break;
    case 0xCE: if (c->of) int_call(w, c, 4); break;
    case 0xCF: c->ip = pop(w, c); c->sr[CS] = pop(w, c); setf(w, c, pop(w, c)); c->cyc -= 4; c->chk = 1; break;
    case 0xD4: { uint8_t b = fetch8(w, c); if (!b) { int_call(w, c, 0); break; }
        uint8_t al = c->r[AX] & 0xFF; c->r[AX] = ((al / b) << 8) | (al % b); szp(w, c, c->r[AX] & 0xFF, 0); break; }
    case 0xD5: { uint8_t b = fetch8(w, c); uint8_t al = (c->r[AX] & 0xFF) + ((c->r[AX] >> 8) * b);
        c->r[AX] = al; szp(w, c, al, 0); break; }
    case 0xD6: case 0xD7: set8(c, 0, rd8(w, phys(w, c, c->ovr >= 0 ? c->ovr : DS, (uint16_t)(c->r[BX] + (c->r[AX] & 0xFF))))); break;
    case 0xD8: case 0xD9: case 0xDA: case 0xDB: case 0xDC: case 0xDD: case 0xDE: case 0xDF: modrm(w, c); break;
    case 0xE0: case 0xE1: case 0xE2: case 0xE3: {
        int8_t d = fetch8(w, c); int take;
        if (op == 0xE3) take = c->r[CX] == 0;
        else {
            c->r[CX]--; take = c->r[CX] != 0;
            if (op == 0xE0) take = take && !c->zf; else if (op == 0xE1) take = take && c->zf;
        }
        if (take) { c->ip += d; c->cyc -= 3; if (d < 0) idle_check(w, c); } break; }
    case 0xE4: set8(c, 0, in8(w, fetch8(w, c))); break;
    case 0xE5: { uint8_t p = fetch8(w, c); c->r[AX] = in8(w, p) | (in8(w, p + 1) << 8); break; }
    case 0xE6: out_cpu(w, c, fetch8(w, c), c->r[AX] & 0xFF); c->chk = 1; break;
    case 0xE7: { uint8_t p = fetch8(w, c); out_cpu(w, c, p, c->r[AX] & 0xFF); out_cpu(w, c, p + 1, c->r[AX] >> 8); c->chk = 1; break; }
    case 0xE8: { int16_t d = fetch16(w, c); push(w, c, c->ip); c->ip += d; c->cyc -= 3; break; }
    case 0xE9: { int16_t d = fetch16(w, c); c->ip += d; c->cyc -= 3; if (d < 0) idle_check(w, c); break; }
    case 0xEA: { uint16_t o = fetch16(w, c), s = fetch16(w, c); c->ip = o; c->sr[CS] = s; c->cyc -= 4; break; }
    case 0xEB: { int8_t d = fetch8(w, c); c->ip += d; c->cyc -= 3; if (d < 0) idle_check(w, c); break; }
    case 0xEC: set8(c, 0, in8(w, c->r[DX] & 0xFF)); break;
    case 0xED: { uint8_t p = c->r[DX]; c->r[AX] = in8(w, p) | (in8(w, p + 1) << 8); break; }
    case 0xEE: out_cpu(w, c, c->r[DX] & 0xFF, c->r[AX] & 0xFF); c->chk = 1; break;
    case 0xEF: { uint8_t p = c->r[DX]; out_cpu(w, c, p, c->r[AX] & 0xFF); out_cpu(w, c, p + 1, c->r[AX] >> 8); c->chk = 1; break; }
    case 0xF4: c->halted = 1; c->chk = 1; break;
    case 0xF5: c->cf ^= 1; break;
    case 0xF6: case 0xF7: {
        int wide = op & 1; modrm(w, c);
        uint32_t v = rm_get(w, c, wide);
        switch (c->reg) {
        case 0: case 1: alu(w, c, 4, v, wide ? fetch16(w, c) : fetch8(w, c), wide); break;
        case 2: rm_set(w, c, wide, ~v); break;
        case 3: rm_set(w, c, wide, alu(w, c, 5, 0, v, wide)); c->cf = (v & (wide ? 0xFFFF : 0xFF)) != 0; break;
        case 4: do_mul(w, c, wide, 0, v); break;
        case 5: do_mul(w, c, wide, 1, v); break;
        case 6: do_div(w, c, wide, 0, v); break;
        default: do_div(w, c, wide, 1, v); break;
        }
        break; }
    case 0xF8: c->cf = 0; break;
    case 0xF9: c->cf = 1; break;
    case 0xFA: c->iff = 0; break;
    case 0xFB: c->iff = 1; c->chk = 1; break;
    case 0xFC: c->df = 0; break;
    case 0xFD: c->df = 1; break;
    case 0xFE: { modrm(w, c); uint32_t v = rm_get(w, c, 0); int k = c->cf;
        if (c->reg == 0) rm_set(w, c, 0, alu(w, c, 0, v, 1, 0)); else rm_set(w, c, 0, alu(w, c, 5, v, 1, 0));
        c->cf = k; break; }
    case 0xFF: {
        modrm(w, c);
        switch (c->reg) {
        case 0: { uint32_t v = rm_get(w, c, 1); int k = c->cf; rm_set(w, c, 1, alu(w, c, 0, v, 1, 1)); c->cf = k; break; }
        case 1: { uint32_t v = rm_get(w, c, 1); int k = c->cf; rm_set(w, c, 1, alu(w, c, 5, v, 1, 1)); c->cf = k; break; }
        case 2: { uint16_t t = rm_get(w, c, 1); push(w, c, c->ip); c->ip = t; c->cyc -= 3; break; }
        case 3: if (c->mod != 3) { uint16_t o = rd16s(w, c, c->easeg, c->ea), s = rd16s(w, c, c->easeg, c->ea + 2);
                push(w, c, c->sr[CS]); push(w, c, c->ip); c->ip = o; c->sr[CS] = s; c->cyc -= 4; } break;
        case 4: c->ip = rm_get(w, c, 1); c->cyc -= 3; break;
        case 5: if (c->mod != 3) { c->ip = rd16s(w, c, c->easeg, c->ea); c->sr[CS] = rd16s(w, c, c->easeg, c->ea + 2); c->cyc -= 4; } break;
        default: push(w, c, rm_get(w, c, 1)); break;
        }
        break; }
    default:
        if (!w->badop_n++) { w->badop_op = op; w->badop_cs = c->sr[CS]; w->badop_ip = (uint16_t)(c->ip - 1); }
#ifdef WS_TRACE
        fprintf(stderr, "OPCODE NO IMPLEMENTADO %02X en %04X:%04X\n", op, c->sr[CS], (uint16_t)(c->ip - 1));
#endif
        break;
    }
}

/* ---------------------------------------------------------------- video */

static void build_tables(void) {
    if (col12_ready) return;
    for (int i = 0; i < 4096; i++) {
        int r = (i >> 8) & 15, g = (i >> 4) & 15, b = i & 15;
        col12[i] = (uint16_t)(((r * 31 / 15) << 11) | ((g * 63 / 15) << 5) | (b * 31 / 15));
    }
    for (int b = 0; b < 256; b++) {
        uint32_t v = 0;
        for (int x = 0; x < 8; x++) v |= (uint32_t)((b >> (7 - x)) & 1) << (28 - 4 * x);
        exp8[b] = v;
        par8[b] = !__builtin_parity(b);
        opclass[b] = (uint8_t)(((b == 0x26 || b == 0x2E || b == 0x36 || b == 0x3E || b == 0xF0 || b == 0xF2 || b == 0xF3) ? 1 : 0) |
                               ((b < 0x40 && (b & 7) < 6) ? 2 : 0));
    }
    col12_ready = 1;
}

static inline uint16_t gray565(int shade) {  /* 0 = blanco, 15 = negro; mismo convertidor que el color */
    return col12[(15 - shade) * 0x111];
}

/* Paletas de color: consola Color Y modo color activo (puerto 0x60 bit 7). Una WonderSwan Color en modo
 * monocromo (al arrancar, o juegos que lo usan) toma las paletas de los puertos de tonos como la monocroma. */
static inline int cmode(const ws_t *w) { return w->color && (w->io[0x60] & 0x80); }

/* Color de paleta en 12 bits (0x0RGB) */
static uint16_t pal12(const ws_t *w, int pal, int c) {
    if (cmode(w)) {
        const uint8_t *p = w->iram + 0xFE00 + pal * 32 + c * 2;
        return (p[0] | (p[1] << 8)) & 0xFFF;
    } else {
        uint8_t b = w->io[0x20 + pal * 2 + (c >> 1)];
        int shade = ((c & 1) ? b >> 4 : b) & 7;
        uint8_t pool = w->io[0x1C + (shade >> 1)];
        return (uint16_t)((15 - (((shade & 1) ? pool >> 4 : pool) & 15)) * 0x111);
    }
}

/* Cache de paleta: pcache[pal*16 + color] en RGB565 y pcache12 en 12 bits. Se reconstruye solo si cambian
 * los registros; devuelve 1 si hubo cambios. */
static int refresh_pal(ws_t *w) {
    if (cmode(w)) {
        const uint8_t *p = w->iram + 0xFE00;
        /* sin escrituras en las paginas de paleta desde la ultima vez, no puede haber cambiado (ahorra comparar
         * 512 bytes en cada linea); ws_reset pone pvalid = 0 */
        if (w->pvalid == 2 && !((w->dpage[0xFE] | w->dpage[0xFF]) & 4)) return 0;
        w->dpage[0xFE] &= ~4; w->dpage[0xFF] &= ~4;
        if (w->pvalid == 2 && !memcmp(p, w->pshadow, 512)) return 0;
        memcpy(w->pshadow, p, 512);
        w->pvalid = 2;
        for (int i = 0; i < 256; i++) {
            w->pcache12[i] = (p[i * 2] | (p[i * 2 + 1] << 8)) & 0xFFF;
            w->pcache[i] = col12[w->pcache12[i]];
        }
    } else {
        const uint8_t *p = w->io + 0x1C;
        if (w->pvalid == 1 && !memcmp(p, w->pshadow, 36)) return 0;
        memcpy(w->pshadow, p, 36);
        w->pvalid = 1;
        for (int pal = 0; pal < 16; pal++)
            for (int c = 0; c < 4; c++) {
                w->pcache12[pal * 16 + c] = pal12(w, pal, c);
                w->pcache[pal * 16 + c] = col12[w->pcache12[pal * 16 + c]];
            }
    }
    return 1;
}

/* Fila de 8 pixeles de un tile como 8 nibbles (pixel 0 = nibble alto). m = modo de color del puerto 0x60. */
static inline uint32_t tile_pix(const ws_t *w, int tile, int row, int m) {
    if (m & 0x40) {
        const uint8_t *t = w->iram + 0x4000 + tile * 32 + row * 4;
        if (m & 0x20) return ((uint32_t)t[0] << 24) | ((uint32_t)t[1] << 16) | ((uint32_t)t[2] << 8) | t[3];
        return exp8[t[0]] | (exp8[t[1]] << 1) | (exp8[t[2]] << 2) | (exp8[t[3]] << 3);
    }
    const uint8_t *t = w->iram + 0x2000 + tile * 16 + row * 2;
    return exp8[t[0]] | (exp8[t[1]] << 1);
}

static void draw_layer(ws_t *w, int y, uint32_t map, int scx, int scy, int fg, int m, uint32_t trmask,
                       uint16_t *line, uint8_t *opq) {
    int sy = (y + scy) & 255, trow = sy >> 3, row = sy & 7;
    const uint8_t *mp = w->iram + (map & 0xF800) + trow * 64;
    int x = 0, sx = scx & 255;
    /* ventana de la pantalla 2 (puerto 0x00 bit 5 = activar, bit 4 = 0 dentro / 1 fuera; coordenadas inclusivas) */
    int wmode = 0, wx1 = 0, wx2 = 0, yin = 0;
    if (fg && (w->io[0x00] & 0x20)) {
        wmode = (w->io[0x00] & 0x10) ? 2 : 1;
        wx1 = w->io[0x08]; wx2 = w->io[0x0A];
        yin = y >= w->io[0x09] && y <= w->io[0x0B];
    }
    while (x < WS_W) {
        int px = sx & 7;
        const uint8_t *ep = mp + ((sx >> 3) << 1);
        uint16_t e = ep[0] | (ep[1] << 8);
        int tile = e & 0x1FF, pal = (e >> 9) & 15;
        if (w->color) tile |= ((e >> 13) & 1) << 9;
        uint32_t pix = tile_pix(w, tile, (e & 0x8000) ? 7 - row : row, m);
        const uint16_t *pc = w->pcache + pal * 16;
        int hf = (e & 0x4000) != 0, tr = (trmask >> pal) & 1;
        int n = 8 - px;
        if (n > WS_W - x) n = WS_W - x;
        if (!fg && !tr) {                             /* BG con paleta opaca: sin mascara de opacidad */
            uint16_t *d = line + x;
            if (!hf) for (int i = 0; i < n; i++) d[i] = pc[(pix >> (28 - 4 * (px + i))) & 15];
            else     for (int i = 0; i < n; i++) d[i] = pc[(pix >> (4 * (px + i))) & 15];
        } else if (!fg) {                             /* BG con color 0 transparente: deja el color de fondo (0x01) */
            if (pix) for (int i = 0; i < n; i++) {
                int c = (pix >> (hf ? 4 * (px + i) : 28 - 4 * (px + i))) & 15;
                if (c) line[x + i] = pc[c];
            }
        } else if (!(tr && pix == 0)) {               /* FG: un tile vacio y transparente no pinta nada */
            for (int i = 0; i < n; i++) {
                int c = (pix >> (hf ? 4 * (px + i) : 28 - 4 * (px + i))) & 15;
                if (c == 0 && tr) continue;
                if (wmode) {
                    int in = yin && x + i >= wx1 && x + i <= wx2;
                    if ((wmode == 1) != in) continue;
                }
                opq[x + i] = 1;
                line[x + i] = pc[c];
            }
        }
        x += n;
        sx = (sx + n) & 255;
    }
}

static void draw_sprites(ws_t *w, int y, int m, uint32_t trmask, uint16_t *line, const uint8_t *opq) {
    const uint8_t *tab = w->spr_lat[w->spr_cur];      /* copia tomada en la linea 142 */
    int n = w->spr_lat_n[w->spr_cur];
    /* ventana de sprites (puerto 0x00 bit 3): cada sprite elige con el bit 12 de su atributo si se ve dentro (0) o fuera (1) */
    int swin = (w->io[0x00] & 8) != 0, sx1 = w->io[0x0C], sx2 = w->io[0x0E];
    int syin = y >= w->io[0x0D] && y <= w->io[0x0F];
    /* Como el hardware: entre sprites gana el de indice mas bajo (taken), y solo despues ese pixel se compara con el FG
     * segun su bit de prioridad (si queda detras de un FG opaco se ve el FG, no otro sprite de debajo). */
    uint8_t taken[WS_W];
    memset(taken, 0, sizeof taken);
    for (int i = 0; i < n; i++) {
        const uint8_t *s = tab + i * 4;
        int ry = (y - s[2]) & 255;
        if (ry >= 8) continue;
        uint16_t attr = s[0] | (s[1] << 8);
        int pal = 8 + ((attr >> 9) & 7);
        uint32_t pix = tile_pix(w, attr & 0x1FF, (attr & 0x8000) ? 7 - ry : ry, m);
        const uint16_t *pc = w->pcache + pal * 16;
        int hf = (attr & 0x4000) != 0, tr = (trmask >> pal) & 1, over = (attr & 0x2000) != 0;
        for (int px = 0; px < 8; px++) {
            int x = (s[3] + px) & 255;
            if (x >= 248) x -= 256;
            if (x < 0 || x >= WS_W) continue;
            int c = (pix >> (28 - 4 * (hf ? 7 - px : px))) & 15;
            if (c == 0 && tr) continue;
            if (swin && ((attr & 0x1000) != 0) == (syin && x >= sx1 && x <= sx2)) continue;
            if (taken[x]) continue;
            taken[x] = 1;
            if (!over && opq[x]) continue;
            line[x] = pc[c];
        }
    }
}

int ws_debug_layers = 7;         /* depuracion: capas que dibuja el render por software (bit0 BG, bit1 FG, bit2 sprites) */
static void render_line(ws_t *w, int y) {
    uint16_t *line = w->fb + y * WS_STRIDE;
    uint8_t opq[WS_W];
    uint8_t d = w->io[0x00] & ws_debug_layers;
    if (!(w->io[0x14] & 1)) { for (int x = 0; x < WS_W; x++) line[x] = 0xFFFF; return; }
    refresh_pal(w);
    uint8_t bg = w->io[0x01];
    uint16_t bgc;
    if (cmode(w)) bgc = w->pcache[(bg >> 4) * 16 + (bg & 15)];
    else { uint8_t pool = w->io[0x1C + ((bg & 7) >> 1)]; bgc = gray565(((bg & 1) ? pool >> 4 : pool) & 15); }
    for (int x = 0; x < WS_W; x++) line[x] = bgc;
    int m = w->color ? (w->io[0x60] & 0xE0) : 0;
    uint32_t trmask = cmode(w) ? 0xFFFFu : 0xF0F0u;     /* paletas con color 0 transparente */
    if (d) memset(opq, 0, sizeof opq);                 /* tambien con solo sprites: draw_sprites lo lee (logo de Bokan Densetsu) */
    if (d & 1) draw_layer(w, y, (w->io[0x07] & 0x0F) << 11, w->io[0x10], w->io[0x11], 0, m, trmask, line, opq);
    if (d & 2) draw_layer(w, y, ((w->io[0x07] >> 4) & 0x0F) << 11, w->io[0x12], w->io[0x13], 1, m, trmask, line, opq);
    if (d & 4) draw_sprites(w, y, m, trmask, line, opq);
}

/* ---------------------------------------------------------------- tiles y escena */

static void decode_tile_to(ws_t *w, int t, int m, uint8_t *cache, uint8_t *empty) {
    uint8_t *o = cache + t * 64;
    uint32_t any = 0;
    for (int row = 0; row < 8; row++) {
        uint32_t pix = tile_pix(w, t, row, m);
        any |= pix;
        for (int x = 0; x < 8; x++) o[row * 8 + x] = (pix >> (28 - 4 * x)) & 15;
    }
    empty[t] = (any == 0);
}
static void decode_tile(ws_t *w, int t, int m) { decode_tile_to(w, t, m, w->tcache, w->tempty); }

/* Detecta cambios reales en los datos de tiles y re-decodifica solo lo cambiado. Devuelve 1 si hubo cambios. */
static int tiles_sync(ws_t *w) {
    int m = w->color ? (w->io[0x60] & 0xE0) : 0;
    int mode = m & 0x60, mode4 = (m & 0x40) != 0;
    int ntile = w->color ? 1024 : 512;
    ws_scene_t *sc = &w->scene;
    int changed = 0;
    if (!w->tinit || w->tmode != mode) {
        memcpy(w->tshadow, w->iram + 0x2000, sizeof w->tshadow);
        memset(w->tneed, 1, sizeof w->tneed);
        for (int p = 0x20; p < 0xC0; p++) w->dpage[p] &= ~1;
        w->tinit = 1; w->tmode = mode; sc->all_dirty = 1; changed = 1;
    } else {
        for (int p = 0x20; p < 0xC0; p++) {
            if (!(w->dpage[p] & 1)) continue;
            w->dpage[p] &= ~1;
            uint8_t *sh = w->tshadow + (p - 0x20) * 256;
            if (!memcmp(w->iram + p * 256, sh, 256)) continue;
            memcpy(sh, w->iram + p * 256, 256);
            changed = 1;
            if (!mode4) { int f = (p - 0x20) * 16; for (int k = 0; k < 16 && f + k < 1024; k++) w->tneed[f + k] = 1; }
            else if (p >= 0x40) { int f = (p - 0x40) * 8; for (int k = 0; k < 8; k++) w->tneed[f + k] = 1; }
        }
    }
    if (w->tpending) { w->tpending = 0; changed = 1; }     /* cambios detectados a mitad del frame anterior */
    if (changed) {
        for (int t = 0; t < ntile; t++) {
            if (!w->tneed[t]) continue;
            w->tneed[t] = 0;
            decode_tile(w, t, m);
            if (sc->ndirty < 1024) sc->dirty[sc->ndirty++] = (uint16_t)t; else sc->all_dirty = 1;
        }
    }
    return changed;
}

/* Cambios de tiles con el frame en curso. Los tiles cambiados pasan a la version B (atlas B) desde la banda
 * que se abrira ahora; el atlas A conserva el estado de inicio de frame para las lineas ya descritas.
 * Devuelve 0 = nada, 1 = versiones nuevas (hay que partir la banda), -1 = no representable (a software). */
static int tiles_midframe(ws_t *w) {
    int m = w->color ? (w->io[0x60] & 0xE0) : 0;
    int mode = m & 0x60, mode4 = (m & 0x40) != 0;
    int ntile = w->color ? 1024 : 512;
    ws_scene_t *sc = &w->scene;
    int any = 0, bad = 0;
    /* ¿alguna pagina de tiles sucia? lecturas de 64 bits sobre dpage[0x20..0xBF] (bit0) */
    const uint64_t *dp = (const uint64_t *)(const void *)&w->dpage[0x20];
    uint64_t acc = 0;
    for (int i = 0; i < 20; i++) acc |= dp[i];
    if (!(acc & 0x0101010101010101ull)) return 0;
    if (w->tmode != mode) {                         /* cambio de modo de tiles a mitad de frame */
        for (int p = 0x20; p < 0xC0; p++) w->dpage[p] &= ~1;
        return -1;
    }
    for (int p = 0x20; p < 0xC0; p++) {
        if (!(w->dpage[p] & 1)) continue;
        w->dpage[p] &= ~1;
        uint8_t *sh = w->tshadow + (p - 0x20) * 256;
        const uint8_t *cur = w->iram + p * 256;
        if (!memcmp(cur, sh, 256)) continue;
        int first, per, size;
        if (!mode4) { first = (p - 0x20) * 16; per = 16; size = 16; }
        else if (p >= 0x40) { first = (p - 0x40) * 8; per = 8; size = 32; }
        else { memcpy(sh, cur, 256); continue; }
        for (int k = 0; k < per; k++) {
            int t = first + k;
            if (t >= ntile) break;
            if (!memcmp(cur + k * size, sh + k * size, size)) continue;
            w->tneed[t] = 1; w->tpending = 1;        /* el atlas A lo recibira al empezar el proximo frame */
            if (w->tvb[t] != 0xFF) {                 /* ya tenia version B: otra reescritura en este frame */
                /* Escrituras en lineas seguidas (1-2 de separacion) son la misma copia, partida entre lineas: Beat Mania
                 * copia un tile asi en cada frame de la cancion. Se completa la version B (las 1-3 lineas de la copia
                 * ven ya el tile entero) en vez de pasar todo el frame a software. Separadas: a software, como antes. */
                if (w->tile_merge && (int)w->line - (int)w->tvbline[t] <= 2) {
                    decode_tile_to(w, t, m, w->tcacheB, w->temptyB);
                    w->tvbline[t] = (uint8_t)w->line;
                    continue;
                }
                bad = 1; continue;
            }
            decode_tile_to(w, t, m, w->tcacheB, w->temptyB);
            w->tvb[t] = (uint8_t)sc->nbands;         /* aplica desde la banda siguiente */
            w->tvbline[t] = (uint8_t)w->line;
            sc->dirtyB[sc->ndirtyB++] = (uint16_t)t;
            any = 1;
        }
        memcpy(sh, cur, 256);
    }
    return bad ? -1 : any;
}

static void scene_pal_to(ws_t *w, uint16_t *dst) {
    for (int p = 0; p < 16; p++) {
        int tr = cmode(w) ? 1 : ((p & 4) != 0);          /* paleta con color 0 transparente */
        for (int c = 0; c < 16; c++) {
            uint16_t v = w->pcache12[p * 16 + c];
            dst[p * 16 + c] = 0xF000 | v;
            dst[256 + p * 16 + c] = (c == 0 && tr) ? v : (0xF000 | v);
        }
    }
}
static void scene_pal(ws_t *w) { scene_pal_to(w, w->scene.pal); }

static int gen_layer(const ws_t *w, const uint8_t *map, int scx, int scy, int fg, int y0, int y1, ws_quad_t *tmp, int bi) {
    uint32_t trmask = cmode(w) ? 0xFFFFu : 0xF0F0u;
    int n = 0;
    for (int r = (y0 + scy) >> 3; r * 8 - scy < y1; r++) {
        int y = r * 8 - scy;
        const uint8_t *mp = map + (r & 31) * 64;
        for (int c = scx >> 3; c * 8 - scx < WS_W; c++) {
            const uint8_t *ep = mp + ((c & 31) << 1);
            uint16_t e = ep[0] | (ep[1] << 8);
            int tile = e & 0x1FF, pal = (e >> 9) & 15;
            if (w->color) tile |= ((e >> 13) & 1) << 9;
            int vb = w->tvb[tile] <= bi;                                    /* version B (atlas B) para esta banda */
            if ((vb ? w->temptyB[tile] : w->tempty[tile]) && ((trmask >> pal) & 1)) continue;   /* tile vacio y transparente */
            ws_quad_t *q = &tmp[n++];
            q->x = (int16_t)(c * 8 - scx); q->y = (int16_t)y;
            q->tile = (uint16_t)(tile | (vb ? 1024 : 0)); q->pal = (uint8_t)pal; q->flip = (uint8_t)((e >> 14) & 3);
        }
    }
    return n;
}

static void bucket(ws_quad_t *dst, uint16_t first[17], const ws_quad_t *tmp, int n, int base) {
    int cnt[16] = {0}, off[16], pos = base;
    for (int i = 0; i < n; i++) cnt[tmp[i].pal]++;
    for (int p = 0; p < 16; p++) { first[p] = (uint16_t)pos; off[p] = pos; pos += cnt[p]; }
    first[16] = (uint16_t)pos;
    for (int i = 0; i < n; i++) dst[off[tmp[i].pal]++] = tmp[i];
}

/* Abre una banda en la linea l: cabecera + copia del estado. Devuelve -1 si no caben mas bandas. */
static int band_open(ws_t *w, int l) {
    ws_scene_t *sc = &w->scene;
    if (sc->nbands >= w->band_limit) return -1;
    ws_band_t *b = &sc->band[sc->nbands];
    struct bsnap *s = &w->bsnap[sc->nbands];
    memset(b, 0, sizeof *b);
    b->y0 = (uint8_t)l; b->y1 = WS_H;
    b->layers = w->io[0x00] & 7;
    b->lcd = w->io[0x14] & 1;
    b->palset = (uint8_t)w->scene.has_palB;
    if (!b->lcd) { b->bgc = 0xFFFF; b->layers = 0; }
    else {
        uint8_t bg = w->io[0x01];
        if (cmode(w)) b->bgc = w->pcache[(bg >> 4) * 16 + (bg & 15)];
        else { uint8_t pool = w->io[0x1C + ((bg & 7) >> 1)]; b->bgc = gray565(((bg & 1) ? pool >> 4 : pool) & 15); }
    }
    {
        uint8_t d = w->io[0x00];
        b->fgwin = (d & 0x20) ? ((d & 0x10) ? 2 : 1) : 0;
        b->sprwin = (d & 8) ? 1 : 0;
        for (int i = 0; i < 4; i++) { b->fgw[i] = w->io[0x08 + i]; b->sprw[i] = w->io[0x0C + i]; }
    }
    {
        static const uint16_t sz[3] = { 2048, 2048, 512 };
        uint16_t base[3] = { (uint16_t)(((w->io[0x07] & 0x0F) << 11) & 0xF800),
                             (uint16_t)((((w->io[0x07] >> 4) & 0x0F) << 11) & 0xF800),
                             (uint16_t)((w->io[0x04] & 0x3F) << 9) };
        uint8_t *dst[3] = { s->bg, s->fg, s->oam };
        const struct bsnap *prev = sc->nbands ? &w->bsnap[sc->nbands - 1] : NULL;
        s->ref[2] = -1;                                   /* la OAM ya no se copia por banda: se usa spr_lat */
        for (int k = 0; k < 2; k++) {
            s->ref[k] = -1;
            if (!(b->layers & (1 << k))) continue;
            if (prev && prev->ref[k] >= 0 && prev->base[k] == base[k] && !(w->mdirty & (1 << k))) {
                s->ref[k] = prev->ref[k];             /* mismo contenido que la banda anterior: se comparte */
            } else {
                memcpy(dst[k], w->iram + base[k], sz[k]);
                s->ref[k] = (int16_t)sc->nbands;
            }
            s->base[k] = base[k];
        }
        w->mdirty = 0;
    }
    s->scx[0] = w->io[0x10]; s->scy[0] = w->io[0x11]; s->scx[1] = w->io[0x12]; s->scy[1] = w->io[0x13];
    s->first = w->io[0x05] & 127; s->count = w->io[0x06] > 128 ? 128 : w->io[0x06];
    s->sprset = w->spr_cur;
    sc->nbands++;
    w->bopen = 1;
    return 0;
}

/* Cierra la banda `bi` (con y1 ya fijado): genera sus quads y sprites solo para las lineas [y0, y1). */
static void band_finalize(ws_t *w, int bi) {
    ws_scene_t *sc = &w->scene;
    ws_band_t *b = &sc->band[bi];
    const struct bsnap *s = &w->bsnap[bi];
    int y0 = b->y0, y1 = b->y1;
    ws_quad_t tmp[640];
    for (int fg = 0; fg < 2; fg++) {
        if (!(b->layers & (1 << fg))) continue;
        const struct bsnap *src = &w->bsnap[s->ref[fg]];
        int n = gen_layer(w, fg ? src->fg : src->bg, s->scx[fg], s->scy[fg], fg, y0, y1, tmp, bi);
        bucket(sc->quads, fg ? b->fg_first : b->bg_first, tmp, n, sc->nquads);
        sc->nquads += n;
    }
    b->spr_first = (uint16_t)sc->nspr;
    if (b->layers & 4) {
        const uint8_t *tab = w->spr_lat[s->sprset];
        for (int i = w->spr_lat_n[s->sprset] - 1; i >= 0; i--) {
            const uint8_t *sp = tab + i * 4;
            int sy = sp[2], sx = sp[3];
            if ((sy >= 144 && sy <= 248) || (sx >= 224 && sx <= 248)) continue;    /* fuera de pantalla */
            int ty = sy >= 249 ? sy - 256 : sy;
            if (ty + 8 <= y0 || ty >= y1) continue;                                /* fuera de la banda */
            uint16_t attr = sp[0] | (sp[1] << 8);
            ws_quad_t *q = &sc->spr[sc->nspr++];
            q->x = (int16_t)(sx >= 249 ? sx - 256 : sx);
            q->y = (int16_t)ty;
            q->tile = (uint16_t)((attr & 0x1FF) | (w->tvb[attr & 0x1FF] <= bi ? 1024 : 0));
            q->pal = (uint8_t)(8 + ((attr >> 9) & 7));
            q->flip = (uint8_t)(((attr >> 14) & 3) | ((attr & 0x2000) ? 4 : 0) | ((attr & 0x1000) ? 8 : 0));
        }
    }
    b->spr_count = (uint16_t)(sc->nspr - b->spr_first);
}

/* puertos 0x04-0x06 (tabla de sprites) fuera: solo cuentan al copiarse en la linea 142 (spr_newlatch parte la banda) */
static const uint8_t sig_ports[17] = { 0x00, 0x01, 0x07, 0x10, 0x11, 0x12, 0x13, 0x14, 0x60,
                                        0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F };   /* ventanas: cambian la banda */

static int sig_changed(ws_t *w) {
    int ch = 0;
    for (int i = 0; i < (int)sizeof sig_ports; i++)
        if (w->sig[i] != w->io[sig_ports[i]]) { w->sig[i] = w->io[sig_ports[i]]; ch = 1; }
    return ch;
}

/* Mapas de BG/FG y OAM tocados desde la ultima comprobacion (solo las paginas que estan en uso). */
static int map_dirty(ws_t *w) {
    uint8_t d = w->io[0x00];
    int dirty = 0, p, n;
    for (int k = 0; k < 2; k++) {
        if (k == 0 && (d & 1)) { p = ((w->io[0x07] & 0x0F) << 11) >> 8; n = 8; }
        else if (k == 1 && (d & 2)) { p = (((w->io[0x07] >> 4) & 0x0F) << 11) >> 8; n = 8; }
        else continue;
        int dk = 0;
        for (int i = 0; i < n; i++) { dk |= w->dpage[p + i] & 2; w->dpage[p + i] &= ~2; }
        if (dk) dirty |= 1 << k;
    }
    w->mdirty |= (uint8_t)dirty;
    return dirty;
}

/* Escena: la PVR pinta sprites detras del FG, FG y sprites delante, en ese orden. Si un sprite "detras" con indice
 * menor tapa en algun pixel opaco a uno "delante" (Final Fantasy, menu de oficios), el hardware ensena el de detras (o el
 * FG) y la PVR el de delante. Devuelve la primera linea >= from donde pasa (o 255): desde ahi, respaldo por software. */
static int spr_conflict(ws_t *w, int set, int from) {
    const uint8_t *tab = w->spr_lat[set];
    int n = w->spr_lat_n[set], best = 255;
    int m = w->color ? (w->io[0x60] & 0xE0) : 0;
    uint32_t trmask = cmode(w) ? 0xFFFFu : 0xF0F0u;
    for (int i = 0; i < n; i++) {
        const uint8_t *a = tab + i * 4;
        uint16_t aa = a[0] | (a[1] << 8);
        if (aa & 0x2000) continue;                                  /* L: detras del FG */
        int ay = a[2] >= 249 ? a[2] - 256 : a[2], ax = a[3] >= 249 ? a[3] - 256 : a[3];
        if ((a[2] >= 144 && a[2] <= 248) || (a[3] >= 224 && a[3] <= 248)) continue;
        for (int j = i + 1; j < n; j++) {
            const uint8_t *b = tab + j * 4;
            uint16_t ba = b[0] | (b[1] << 8);
            if (!(ba & 0x2000)) continue;                           /* H: delante, indice mayor */
            if ((b[2] >= 144 && b[2] <= 248) || (b[3] >= 224 && b[3] <= 248)) continue;
            int by = b[2] >= 249 ? b[2] - 256 : b[2], bx = b[3] >= 249 ? b[3] - 256 : b[3];
            int dx = bx - ax;
            if (dx <= -8 || dx >= 8 || by - ay <= -8 || by - ay >= 8) continue;
            int y0 = ay > by ? ay : by, y1 = (ay < by ? ay : by) + 8;
            if (y0 < from) y0 = from;
            if (y1 > WS_H) y1 = WS_H;
            for (int y = y0; y < y1 && y < best; y++) {
                int mk[2];
                for (int k = 0; k < 2; k++) {
                    const uint8_t *sp = k ? b : a;
                    uint16_t at = k ? ba : aa;
                    int sy = k ? by : ay, ry = y - sy;
                    int pal = 8 + ((at >> 9) & 7), tr = (trmask >> pal) & 1;
                    uint32_t pix = tile_pix(w, at & 0x1FF, (at & 0x8000) ? 7 - ry : ry, m);
                    int msk = 0;
                    for (int px = 0; px < 8; px++) {
                        int c = (pix >> (28 - 4 * ((at & 0x4000) ? 7 - px : px))) & 15;
                        if (c || !tr) msk |= 1 << px;
                    }
                    mk[k] = msk;
                    (void)sp;
                }
                int ov = dx >= 0 ? (mk[0] & (mk[1] << dx)) : ((mk[0] << -dx) & mk[1]);
                if (ov) { best = y; break; }
            }
        }
    }
    return best;
}

static void scene_line(ws_t *w, int l) {
    ws_scene_t *sc = &w->scene;
    if (sc->sw_from < WS_H) { render_line(w, l); return; }
    int fallback = 0, why = 1, mf = 0, pch = 0;
    if (l == 0) w->spr_conf = (uint8_t)spr_conflict(w, w->spr_cur, 0);
    else if (l == 142) w->spr_conf = (uint8_t)spr_conflict(w, w->spr_cur, 142);   /* copia nueva de la tabla */
    if (l == 0) {
        tiles_sync(w);
        refresh_pal(w);
        scene_pal(w);
        sig_changed(w);
        map_dirty(w);
        w->mdirty = 7;                              /* la primera banda del frame siempre copia */
        w->spr_newlatch = 0;
        if (band_open(w, 0)) fallback = 1;
    } else if ((mf = tiles_midframe(w)) < 0) {
        fallback = 1; why = 2;                      /* tile reescrito dos veces en el frame, o cambio de modo de tiles */
    } else if ((pch = refresh_pal(w)) && sc->has_palB) {
        fallback = 1; why = 3;                      /* segundo cambio de paleta en el frame: la PVR solo tiene sitio para dos */
    } else {
        if (pch) { scene_pal_to(w, sc->palB); sc->has_palB = 1; }   /* las bandas desde aqui usan la paleta B */
        int ch = sig_changed(w);
        ch |= map_dirty(w);
        ch |= w->spr_newlatch;                      /* copia nueva de la tabla de sprites (linea 142) */
        w->spr_newlatch = 0;
        ch |= mf;                                   /* versiones B nuevas: las bandas siguientes las usan */
        ch |= pch;
        if (ch) {
            sc->band[sc->nbands - 1].y1 = (uint8_t)l;
            band_finalize(w, sc->nbands - 1);
            w->bopen = 0;
            if (band_open(w, l)) fallback = 1;
        }
    }
    if (!fallback && l >= w->spr_conf) { fallback = 1; why = 1; }   /* sprites que la PVR no puede ordenar */
    if (fallback) {
        /* la banda en curso (si la hay y no estaba ya cerrada) acaba en l */
        if (w->bopen) { sc->band[sc->nbands - 1].y1 = (uint8_t)l; band_finalize(w, sc->nbands - 1); w->bopen = 0; }
        sc->sw_from = l; sc->sw_reason = why;
        render_line(w, l);
    }
}

/* Twiddle de PVR (mismo que KallistiOS: TWIDOUT) */
static uint32_t twidtab(uint32_t x) {
    uint32_t r = 0;
    for (int i = 0; i < 10; i++) r |= (x & (1u << i)) << i;
    return r;
}
static uint32_t twidout(uint32_t x, uint32_t y) { return twidtab(y) | (twidtab(x) << 1); }

size_t ws_tile_pvr_offset(int tile) {
    tile &= 1023;                                   /* el atlas B tiene la misma disposicion que el A */
    return (size_t)twidout((uint32_t)(tile & 31) * 4, (uint32_t)(tile >> 5) * 4) * 2;
}

void ws_tile_encode_pvr4(const ws_t *w, int tile, uint8_t out[32]) {
    const uint8_t *px = tile >= 1024 ? w->tcacheB + (tile - 1024) * 64 : w->tcache + tile * 64;
    for (int wy = 0; wy < 4; wy++)
        for (int wx = 0; wx < 4; wx++) {
            int x = wx * 2, y = wy * 2, idx = (int)twidout(wx, wy);
            uint16_t v = (uint16_t)(px[y * 8 + x] | (px[(y + 1) * 8 + x] << 4) |
                                    (px[y * 8 + x + 1] << 8) | (px[(y + 1) * 8 + x + 1] << 12));
            out[idx * 2] = v & 0xFF; out[idx * 2 + 1] = v >> 8;
        }
}

const uint8_t *ws_tile_indices(const ws_t *w, int tile) { return tile >= 1024 ? w->tcacheB + (tile - 1024) * 64 : w->tcache + tile * 64; }

void ws_set_skip_render(ws_t *w, int on) { w->skip_render = on; }

void ws_set_scene_band_limit(ws_t *w, int n) { w->band_limit = n < 1 ? 1 : n > WS_SCENE_MAX_BANDS ? WS_SCENE_MAX_BANDS : n; }
void ws_set_scene_tile_merge(ws_t *w, int on) { w->tile_merge = (uint8_t)(on != 0); }

void ws_set_scene_mode(ws_t *w, int on) { w->scene_on = on; w->tinit = 0; w->scene.all_dirty = 1; }
const ws_scene_t *ws_scene(const ws_t *w) { return &w->scene; }

/* ---------------------------------------------------------------- sistema */

ws_t *ws_create(void) {
    ws_t *w = memalign(32, (sizeof(ws_t) + 31) & ~31u);
    if (!w) return NULL;
    memset(w, 0, sizeof *w);
    w->a_rate = 44100;
    w->band_limit = 32;
    w->rtc_base = 946684800u;     /* 1/1/2000 00:00 hasta que el frontal ponga la hora real */
    build_tables();
    return w;
}

void ws_destroy(ws_t *w) {
    if (!w) return;
    free(w->rom);
    free(w->pg_mem);
    free(w);
}

size_t ws_rom_alloc_size(size_t size) {
    size_t p = 0x10000;
    while (p < size) p <<= 1;
    return p;
}

static void rom_setup(ws_t *w, uint32_t p);

int ws_load_rom(ws_t *w, const uint8_t *rom, size_t size) {
    if (size < 0x10000) return -1;
    uint32_t p = (uint32_t)ws_rom_alloc_size(size);
    uint8_t *m = malloc(p);
    if (!m) return -1;
    memset(m, 0xFF, p - size);
    memcpy(m + (p - size), rom, size);
    free(w->rom);
    w->rom = m;
    free(w->pg_mem); w->pg_mem = NULL;
    rom_setup(w, p);
    return 0;
}

int ws_load_rom_owned(ws_t *w, uint8_t *buf, size_t alloc_size) {
    if (alloc_size < 0x10000 || (alloc_size & (alloc_size - 1))) return -1;
    free(w->rom);
    w->rom = buf;
    free(w->pg_mem); w->pg_mem = NULL;
    rom_setup(w, (uint32_t)alloc_size);
    return 0;
}

int ws_load_rom_paged(ws_t *w, size_t size, int cache_banks, ws_bank_reader rd, void *ctx) {
    if (size < 0x10000 || !rd) return -1;
    uint32_t p = (uint32_t)ws_rom_alloc_size(size);
    if ((p >> 16) > 256) return -1;                     /* hasta 16 MB */
    if (cache_banks > (int)(p >> 16)) cache_banks = (int)(p >> 16);
    if (cache_banks > 256) cache_banks = 256;
    if (cache_banks < 16 && cache_banks < (int)(p >> 16)) return -1;   /* 14 ventanas fijas + margen (o la ROM entera) */
    uint8_t *m = memalign(32, (size_t)cache_banks << 16);
    if (!m) return -1;
    free(w->rom); w->rom = NULL;
    free(w->pg_mem);
    w->pg_mem = m; w->pg_n = cache_banks; w->pg_rd = rd; w->pg_ctx = ctx;
    for (int i = 0; i < 256; i++) { w->pg_slot[i] = -1; w->pg_bank[i] = -1; w->pg_stamp[i] = 0; }
    for (int i = 0; i < 16; i++) w->pg_segbank[i] = -1;
    w->pg_clock = 0; w->pg_miss = 0;
    rom_setup(w, p);
    return 0;
}
uint32_t ws_rom_misses(const ws_t *w) { return w->pg_miss; }

static void rom_setup(ws_t *w, uint32_t p) {
    w->rom_banks = p >> 16;
    const uint8_t *foot = w->pg_mem ? pg_get(w, w->rom_banks - 1) + 0xFFF0 : w->rom + p - 16;
    w->color = (foot[7] & 1) | w->force_color;
    w->vertical = foot[12] & 1;
    w->save_type = foot[11];
    w->ieep_bytes = w->color ? 2048 : 128;
    w->ceep_bytes = 0; w->sram_size = 0;
    switch (w->save_type) {
    case 0x10: w->ceep_bytes = 128; break;          /* EEPROM 1 Kbit */
    case 0x50: w->ceep_bytes = 1024; break;         /* EEPROM 8 Kbit */
    case 0x20: w->ceep_bytes = 2048; break;         /* EEPROM 16 Kbit */
    case 0x01: w->sram_size = 8u << 10; break;      /* SRAM 64 Kbit */
    case 0x02: w->sram_size = 32u << 10; break;
    case 0x03: w->sram_size = 128u << 10; break;
    case 0x04: w->sram_size = 256u << 10; break;
    case 0x05: w->sram_size = 512u << 10; break;
    default: break;
    }
    memset(w->ceep, 0xFF, sizeof w->ceep);
    memset(w->ieep, 0xFF, sizeof w->ieep);
    {   /* Perfil del dueno en la EEPROM interna (0x60-0x7F), como Mednafen: la BIOS obliga a rellenarlo la primera vez y
         * hay juegos que lo leen. Super Robot Taisen Compact (1, 2 y 3 partes) lee el grupo sanguineo (0x75): con 0xFF
         * su codigo deja un valor en la pila y acaba colgado. Nombre "WSDC", 1/1/2000, hombre, grupo A. */
        uint8_t *e = w->ieep;
        memset(e + 0x60, 0, 0x20);
        e[0x60] = 0x0B + ('W' - 'A'); e[0x61] = 0x0B + ('S' - 'A'); e[0x62] = 0x0B + ('D' - 'A'); e[0x63] = 0x0B + ('C' - 'A');
        e[0x70] = 0x20; e[0x71] = 0x00;                  /* ano de nacimiento en BCD */
        e[0x72] = 0x01; e[0x73] = 0x01;                  /* mes y dia en BCD */
        e[0x74] = 1;                                     /* sexo: 1 hombre, 2 mujer */
        e[0x75] = 1;                                     /* grupo sanguineo: 1 A, 2 B, 3 O, 4 AB */
        /* Color (2 KB): por encima de 0x80, a cero como en Mednafen. Super Robot Taisen Compact Color pide la palabra
         * 0x1BA (comando de 6 bits leido con direccion de 10): con 0xFF se colgaba igual que la mono sin perfil. */
        if (w->ieep_bytes > 0x80) memset(e + 0x80, 0, (size_t)w->ieep_bytes - 0x80);
    }
    memset(w->sram, 0, sizeof w->sram);
    /* por si el mismo ws_t ya tenia otra ROM: cache de tiles/paleta y audio desde cero */
    w->tinit = 0; w->scene.all_dirty = 1; w->pvalid = 0; w->a_r = w->a_w;
    ws_reset(w);
}

void ws_reset(ws_t *w) {
    memset(w->iram, 0, sizeof w->iram);
    memset(w->io, 0, sizeof w->io);
    memset(&w->c, 0, sizeof w->c);
    w->spr_lat_n[0] = w->spr_lat_n[1] = 0; w->spr_cur = 0; w->spr_newlatch = 0;
    w->c.sr[CS] = 0xFFFF; w->c.ip = 0;
    w->c.r[SP] = 0x2000;  /* la BIOS deja la pila en 0000:2000; hay juegos que no la fijan (Digimon Tamers Battle Spirit:
                           * con SP=0 la pila bajaba desde 0xFFFE, encima de la RAM de paletas de la Color) */
    w->cyc_debt = 0; w->line = 0; w->irq_status = 0;
    w->io[0xC0] = w->io[0xC1] = w->io[0xC2] = w->io[0xC3] = 0xFF;
    w->io[0xA0] = w->color ? 0x87 : 0x85;
    w->io[0x14] = 1;     /* la BIOS deja el LCD encendido */
    /* ...y el temporizador de VBlank activo y en repeticion (contador a 0: no dispara hasta que el juego ponga A6/A7).
     * Taikyoku Igo pone A6=1, habilita su IRQ y espera un contador que solo sube con ella; nunca toca los bits 2-3 de A2
     * (sus dos escrituras son lee-modifica-escribe de los bits 0-1). */
    w->io[0xA2] = 0x0C;
    w->io[0x1C] = 0x10; /* shades por defecto: 0..7 a blanco->negro */
    w->io[0x1D] = 0x32; w->io[0x1E] = 0x54; w->io[0x1F] = 0x76;
    memset(w->dummy, 0xFF, sizeof w->dummy);
    w->ie_prot = 0; w->ce_wen = 0; w->ie_rd = 0; w->ce_rd = 0;
    w->pvalid = 0;
    remap(w);
}

/* Un boton que pasa de suelto a pulsado lanza la IRQ 1 (tecla), como Mednafen. */
static void raise_irq(ws_t *w, int bit);
void ws_set_input(ws_t *w, uint16_t b) {
    if (b & ~w->keys) { raise_irq(w, 1); w->c.chk = 1; }
    w->keys = b;
}

static void hb_tick(ws_t *w) {
    uint8_t c = w->io[0xA2];
    if ((c & 1) && w->hb_cnt) {
        if (--w->hb_cnt == 0) {
            raise_irq(w, 7);
            /* sin repeticion el contador se queda a 0 pero el temporizador sigue activo (como Mednafen): escribir
             * A4/A5 lo vuelve a armar. Glocal Hexcite arma asi su musica (antes se apagaba el bit y quedaba muda). */
            if (c & 2) w->hb_cnt = w->io[0xA4] | (w->io[0xA5] << 8);
        }
    }
}

static void vb_tick(ws_t *w) {
    w->rtc_frames++;
    uint8_t c = w->io[0xA2];
    if ((c & 4) && w->vb_cnt) {
        if (--w->vb_cnt == 0) {
            raise_irq(w, 5);
            if (c & 8) w->vb_cnt = w->io[0xA6] | (w->io[0xA7] << 8);   /* sin repeticion: igual que el de linea */
        }
    }
}


/* ---------------------------------------------------------------- audio
 * 4 canales de wavetable (32 muestras de 4 bits en IRAM), canal 2 con modo voz, canal 3 con sweep,
 * canal 4 con ruido LFSR. Se sintetiza por línea de barrido con el estado de los registros en ese
 * momento. NOTA: la tabla de taps del ruido y el sweep no están verificados contra hardware. */
static const uint8_t noise_taps[8] = { 14, 10, 13, 4, 8, 6, 9, 11 };

static inline int ch_period(ws_t *w, int c) {
    int f = (w->io[0x80 + c * 2] | (w->io[0x81 + c * 2] << 8)) & 0x7FF;
    return 2048 - f;
}

static void snd_sample(ws_t *w, int adv) {
    uint8_t ctl = w->io[0x90];
    int l = 0, r = 0;
    for (int c = 0; c < 4; c++) {
        if (!(ctl & (1 << c))) continue;
        int per = ch_period(w, c);
        int cnt = w->sctr[c] - adv;
        while (cnt <= 0) {
            cnt += per;
            w->spos[c] = (w->spos[c] + 1) & 31;
            if (c == 3 && (ctl & 0x80) && (w->io[0x8E] & 0x10)) {
                int fb = ~(((w->lfsr >> 7) ^ (w->lfsr >> noise_taps[w->io[0x8E] & 7])) & 1) & 1;
                w->lfsr = ((w->lfsr << 1) | fb) & 0x7FFF;
            }
        }
        w->sctr[c] = cnt;
        int s;
        if (c == 1 && (ctl & 0x20)) {                 /* voz */
            s = (w->io[0x89] * 15) >> 4;              /* muestra de 8 bits completa (antes solo el nibble alto) */
            l += s; r += s;                           /* volumen fijo (puerto 0x94 sin emular) */
            continue;
        }
        if (c == 3 && (ctl & 0x80)) s = (w->lfsr & 1) ? 15 : 0;
        else {
            /* tablas de onda en 0x8F * 64: los 8 bits (hasta 0x3FC0, dentro de los 16 KB). Antes se cortaba a 6 bits y
             * Guilty Gear Petit 1/2 (0x84) y Saiyuuki Retribution (0x88) leian otra zona: sin musica. */
            const uint8_t *tb = w->iram + (((uint32_t)w->io[0x8F] << 6) + c * 16);
            uint8_t b = tb[w->spos[c] >> 1];
            s = (w->spos[c] & 1) ? b >> 4 : b & 15;
        }
        uint8_t v = w->io[0x88 + c];
        l += s * (v >> 4); r += s * (v & 15);
    }
    /* bloqueador de continua: y = x - x1 + 0.995 y1 (punto fijo) */
    int xl = l * 32, xr = r * 32;
    int yl = xl - w->dcp_l + (w->dc_l - (w->dc_l >> 7)); w->dcp_l = xl; w->dc_l = yl;
    int yr = xr - w->dcp_r + (w->dc_r - (w->dc_r >> 7)); w->dcp_r = xr; w->dc_r = yr;
    if (yl > 32767) yl = 32767;
    if (yl < -32768) yl = -32768;
    if (yr > 32767) yr = 32767;
    if (yr < -32768) yr = -32768;
    uint32_t i = (w->a_w & (WS_AUDIO_RING - 1)) * 2;
    w->abuf[i] = (int16_t)yl; w->abuf[i + 1] = (int16_t)yr;
    w->a_w++;
    if (w->a_w - w->a_r > WS_AUDIO_RING) w->a_r = w->a_w - WS_AUDIO_RING;   /* desborde: descarta lo viejo */
}

static void snd_line(ws_t *w) {
    sdma_line(w);
    /* sweep del canal 3: cada 8192 ciclos (375 Hz) */
    if ((w->io[0x90] & 0x40) && (w->io[0x90] & 4)) {
        w->sw_div += LINE_CYCLES;
        while (w->sw_div >= 8192) {
            w->sw_div -= 8192;
            if (--w->sw_cnt <= 0) {
                w->sw_cnt = (w->io[0x8D] & 0x1F) + 1;
                int f = (w->io[0x84] | (w->io[0x85] << 8)) & 0x7FF;
                f = (f + (int8_t)w->io[0x8C]) & 0x7FF;
                w->io[0x84] = f & 0xFF; w->io[0x85] = f >> 8;
            }
        }
    }
    w->a_acc += LINE_CYCLES * (uint32_t)w->a_rate;
    while (w->a_acc >= 3072000u) {
        w->a_acc -= 3072000u;
        w->a_cyc_rem += 3072000u;
        int adv = (int)(w->a_cyc_rem / (uint32_t)w->a_rate);
        w->a_cyc_rem %= (uint32_t)w->a_rate;
        snd_sample(w, adv);
    }
}

void ws_audio_set_rate(ws_t *w, int hz) { w->a_rate = hz > 8000 ? hz : 8000; }
int ws_audio_avail(const ws_t *w) { return (int)(w->a_w - w->a_r); }
void ws_audio_clear(ws_t *w) { w->a_r = w->a_w; }

int ws_audio_read(ws_t *w, int16_t *out, int max_frames) {
    int n = 0;
    while (n < max_frames && w->a_r != w->a_w) {
        uint32_t i = (w->a_r & (WS_AUDIO_RING - 1)) * 2;
        out[n * 2] = w->abuf[i]; out[n * 2 + 1] = w->abuf[i + 1];
        w->a_r++; n++;
    }
    return n;
}

#ifdef WS_DCPROF
extern uint64_t ws_prof_ns(void);
uint64_t ws_prof_acc[4];
#define PT(v) uint64_t v = ws_prof_ns()
#else
#define PT(v)
#endif
/* La CPU durante una linea. El estado se copia a una variable local (cc) y vuelve a w->c al final: dentro del bucle
 * todo el interprete esta inlineado y nada recibe &cc, asi gcc puede tenerlo en registros/pila sin releerlo. */
static void __attribute__((noinline)) cpu_line(ws_t *w) {
    cpu_t cc = w->c, *c = &cc;
    c->cyc += LINE_CYCLES;
    c->chk = 1;
    for (;;) {
        /* IRQ, HLT y ciclos de GDMA solo pueden cambiar con OUT/STI/POPF/IRET/HLT (que ponen chk) o entre lineas:
         * mismo orden que comprobandolo antes de cada instruccion, sin pagarlo en todas. */
        if (__builtin_expect(c->chk, 0)) {
            c->chk = 0;
            c->cyc -= w->cyc_debt; w->cyc_debt = 0;               /* GDMA lanzado por un OUT */
            if (__builtin_expect(w->pf_delay, 0)) {                /* cola de precarga (out_cpu): una instruccion mas */
                if (--w->pf_delay) c->chk = 1;
                else w->segp[w->pf_seg] = w->pf_new;
            }
            if (c->cyc <= 0) break;
            uint8_t pend = w->irq_status & w->io[0xB2];
            if (pend) c->halted = 0;            /* HLT despierta con cualquier IRQ habilitada aunque IF=0 (CLI+HLT:
                                                 * Bakusou Dekatora Densetsu); sin IF sigue tras el HLT sin saltar */
            if (pend && c->iff) {
                int bit = 7;
                while (!(pend & (1 << bit))) bit--;
                int_call(w, c, (w->io[0xB0] & 0xF8) + bit);
                c->cyc -= 20;
            }
            if (c->halted) { c->cyc = 0; break; }
        } else if (c->cyc <= 0) break;
        cpu_step(w, c);
    }
    w->c = cc;
}

/* Linea 142: el hardware copia la tabla de sprites (entradas first..first+count-1 de la tabla en 0x04) */
static void spr_latch(ws_t *w) {
    int n = w->io[0x06], first = w->io[0x05] & 127, c = w->spr_cur ^ 1;
    if (n > 128) n = 128;
    const uint8_t *oam = w->iram + ((w->io[0x04] & 0x3F) << 9);
    for (int i = 0; i < n; i++) memcpy(&w->spr_lat[c][i * 4], oam + ((first + i) & 127) * 4, 4);
    w->spr_lat_n[c] = (uint8_t)n;
    w->spr_cur = (uint8_t)c;
    w->spr_newlatch = 1;
}

static void run_line(ws_t *w, int l) {
    w->line = l;
    if (l == 142) spr_latch(w);
    if (l == 144) { raise_irq(w, 6); vb_tick(w); }
    if (l == w->io[0x03]) raise_irq(w, 4);
    PT(p0);
    cpu_line(w);
    PT(p1);
    if (l < WS_H && !w->skip_render) { if (w->scene_on) scene_line(w, l); else render_line(w, l); }
    PT(p2);
    snd_line(w);
    PT(p3);
#ifdef WS_DCPROF
    ws_prof_acc[0] += p1 - p0; ws_prof_acc[1] += p2 - p1; ws_prof_acc[2] += p3 - p2;
#endif
    hb_tick(w);
}

void ws_run_visible(ws_t *w) {
    if (w->scene_on && !w->skip_render) {
        ws_scene_t *sc = &w->scene;
        sc->nbands = 0; sc->nquads = 0; sc->nspr = 0; sc->sw_from = WS_H; sc->sw_reason = 0; sc->ndirty = 0; sc->all_dirty = 0;
        sc->ndirtyB = 0; memset(w->tvb, 0xFF, sizeof w->tvb);
        sc->has_palB = 0;
        if (!w->tinit) sc->all_dirty = 1;
        w->bopen = 0;
    }
    for (int l = 0; l < WS_H; l++) run_line(w, l);
    if (w->scene_on && !w->skip_render && w->bopen) { band_finalize(w, w->scene.nbands - 1); w->bopen = 0; }   /* y1 = 144 */
}

void ws_run_vblank(ws_t *w) { for (int l = WS_H; l < TOTAL_LINES; l++) run_line(w, l); }

void ws_run_frame(ws_t *w) { ws_run_visible(w); ws_run_vblank(w); }

/* ---------------------------------------------------------------- accesores */

const uint16_t *ws_video(const ws_t *w) { return w->fb; }
int ws_is_color(const ws_t *w) { return w->color; }
void ws_set_rtc_base(ws_t *w, uint32_t secs) { w->rtc_base = secs; w->rtc_frames = 0; }
uint32_t ws_bad_opcodes(const ws_t *w, uint8_t *op, uint16_t *cs, uint16_t *ip) {
    if (op) *op = w->badop_op;
    if (cs) *cs = w->badop_cs;
    if (ip) *ip = w->badop_ip;
    return w->badop_n;
}
void ws_set_force_color(ws_t *w, int on) { w->force_color = (uint8_t)(on != 0); }
int ws_is_vertical(const ws_t *w) { return w->vertical; }
uint8_t *ws_sram(ws_t *w) { return w->sram; }
size_t ws_sram_size(const ws_t *w) { (void)w; return sizeof w->sram; }
void ws_poke(ws_t *w, uint32_t a, uint8_t v) { wr8(w, a, v); }
uint8_t ws_peek(ws_t *w, uint32_t a) { return rd8(w, a); }
uint16_t ws_reg(const ws_t *w, int i) { return w->c.r[i]; }
uint8_t ws_port(const ws_t *w, uint8_t p) { return w->io[p]; }

/* ---------------------------------------------------------------- API de test */

uint16_t ws_flags(const ws_t *w) { cpu_t cc = w->c; return getf((ws_t *)w, &cc); }

/* Ejecuta UNA instruccion (con sus prefijos) colocada en 0000:0100 con los registros dados. */
void ws_test_run(ws_t *w, const uint8_t *code, int n, uint16_t regs[8], uint16_t *flags) {
    cpu_t cc, *c = &cc;
    for (int i = 0; i < n; i++) w->iram[0x100 + i] = code[i];
    cc = w->c;
    for (int i = 0; i < 8; i++) c->r[i] = regs[i];
    for (int i = 0; i < 4; i++) c->sr[i] = 0;
    c->ip = 0x100; c->halted = 0; c->cyc = 0;
    setf(w, c, *flags);
    cpu_step(w, c);
    for (int i = 0; i < 8; i++) regs[i] = c->r[i];
    *flags = getf(w, c);
    w->c = cc;
}

uint64_t ws_icount(const ws_t *w) { return w->icount; }

/* Datos de guardado del cartucho (SRAM o EEPROM segun la cabecera) y EEPROM interna, para cargar/guardar en disco. */
uint8_t *ws_save_data(ws_t *w, size_t *size) {
    if (w->ceep_bytes) { *size = (size_t)w->ceep_bytes; return w->ceep; }
    if (w->sram_size) { *size = w->sram_size; return w->sram; }
    *size = 0; return NULL;
}
uint8_t *ws_ieeprom(ws_t *w, size_t *size) { *size = (size_t)w->ieep_bytes; return w->ieep; }
uint32_t ws_save_counter(const ws_t *w) { return w->save_wr; }

/* ---------------------------------------------------------------- estados guardados (savestates)
 * Solo el estado real de la maquina, campo a campo y en little endian (nada de punteros ni de cachés): CPU, puertos,
 * RAM, SRAM/EEPROM, DMA, timers, sonido y la copia interna de la tabla de sprites. Al cargar se reconstruye lo derivado
 * (bancos, tiles, paleta, escena). Se guarda entre frames. Formato versionado: otra version no se carga. */
#define ST_MAGIC 0x56535357u           /* "WSSV" */
#define ST_VERSION 3             /* 2: + RTC del cartucho; 3: + lectura en vivo del DMA de sonido */

typedef struct { uint8_t *p; size_t n, cap; int err; } stw_t;
static void stw(stw_t *s, const void *d, size_t n) {
    if (s->p && s->n + n <= s->cap) memcpy(s->p + s->n, d, n);
    else if (s->p) s->err = 1;
    s->n += n;
}
static void stw8(stw_t *s, uint32_t v) { uint8_t b = (uint8_t)v; stw(s, &b, 1); }
static void stw16(stw_t *s, uint32_t v) { uint8_t b[2] = { (uint8_t)v, (uint8_t)(v >> 8) }; stw(s, b, 2); }
static void stw32(stw_t *s, uint32_t v) { uint8_t b[4] = { (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24) }; stw(s, b, 4); }

typedef struct { const uint8_t *p; size_t n, pos; int err; } str_t;
static void str_(str_t *s, void *d, size_t n) {
    if (s->pos + n > s->n) { s->err = 1; memset(d, 0, n); return; }
    memcpy(d, s->p + s->pos, n); s->pos += n;
}
static uint32_t str8(str_t *s) { uint8_t b; str_(s, &b, 1); return b; }
static uint32_t str16(str_t *s) { uint8_t b[2]; str_(s, b, 2); return b[0] | (b[1] << 8); }
static uint32_t str32(str_t *s) { uint8_t b[4]; str_(s, b, 4); return b[0] | (b[1] << 8) | (b[2] << 16) | ((uint32_t)b[3] << 24); }

/* SRAM: el tamano declarado, pero al menos la ventana de 64 KB (un juego puede escribir fuera del chip dentro de ella) */
static uint32_t st_sram_len(const ws_t *w) { return w->sram_size ? (w->sram_size < 65536 ? 65536 : w->sram_size) : 65536; }

static void state_io(ws_t *w, stw_t *o, str_t *in) {
    /* una sola lista de campos para guardar (o != NULL) y cargar (in != NULL): no pueden desincronizarse */
#define F8(x)  do { if (o) stw8(o, (x)); else (x) = str8(in); } while (0)
#define F16(x) do { if (o) stw16(o, (x)); else (x) = str16(in); } while (0)
#define F32(x) do { if (o) stw32(o, (uint32_t)(x)); else (x) = str32(in); } while (0)
#define FB(p, n) do { if (o) stw(o, (p), (n)); else str_(in, (p), (n)); } while (0)
    cpu_t *c = &w->c;
    for (int i = 0; i < 8; i++) F16(c->r[i]);
    for (int i = 0; i < 4; i++) F16(c->sr[i]);
    F16(c->ip);
    F8(c->cf); F8(c->pf); F8(c->af); F8(c->zf); F8(c->sf); F8(c->of); F8(c->df); F8(c->iff); F8(c->tf);
    F8(c->halted);
    F32(c->cyc); F32(w->cyc_debt);
    F8(w->irq_status); F16(w->keys); F32(w->line);
    FB(w->io, 256);
    FB(w->iram, 65536);
    FB(w->sram, st_sram_len(w));
    FB(w->ieep, (size_t)w->ieep_bytes);
    FB(w->ceep, (size_t)w->ceep_bytes);
    F16(w->ie_rd); F16(w->ce_rd); F8(w->ie_prot); F8(w->ce_wen);
    F32(w->sd_src); F32(w->sd_len); F32(w->sd_acc);
    F16(w->hb_cnt); F16(w->vb_cnt);
    for (int i = 0; i < 4; i++) { F16(w->sctr[i]); F8(w->spos[i]); }
    F16(w->lfsr); F32(w->sw_div); F32(w->sw_cnt);
    F32(w->a_cyc_rem); F32(w->a_acc);
    F32(w->dc_l); F32(w->dc_r); F32(w->dcp_l); F32(w->dcp_r);
    FB(w->spr_lat, sizeof w->spr_lat); F8(w->spr_lat_n[0]); F8(w->spr_lat_n[1]); F8(w->spr_cur);
    F32(w->rtc_frames); F8(w->rtc_idx);
    F8(w->sd_live);
#undef F8
#undef F16
#undef F32
#undef FB
}

size_t ws_state_save(ws_t *w, uint8_t *buf, size_t cap) {
    stw_t o = { buf, 0, cap, 0 };
    stw32(&o, ST_MAGIC); stw32(&o, ST_VERSION);
    stw8(&o, (uint32_t)w->color); stw32(&o, w->rom_banks); stw32(&o, w->sram_size);
    stw32(&o, (uint32_t)w->ieep_bytes); stw32(&o, (uint32_t)w->ceep_bytes);
    state_io(w, &o, NULL);
    return (buf && o.err) ? 0 : o.n;
}

int ws_state_load(ws_t *w, const uint8_t *buf, size_t len) {
    str_t in = { buf, len, 0, 0 };
    if (str32(&in) != ST_MAGIC) return -1;
    if (str32(&in) != ST_VERSION) return -2;
    /* tiene que ser la misma ROM (o al menos el mismo hardware y memoria de partida) */
    if ((int)str8(&in) != w->color || str32(&in) != w->rom_banks || str32(&in) != w->sram_size ||
        (int)str32(&in) != w->ieep_bytes || (int)str32(&in) != w->ceep_bytes) return -3;
    if (len != ws_state_save(w, NULL, 0)) return -4;   /* comprobado antes de tocar nada: nunca queda a medias */
    state_io(w, NULL, &in);
    if (in.err || in.pos != len) return -4;
    /* reconstruir lo derivado */
    w->c.chk = 1; w->c.ovr = -1;
    remap(w);
    w->il_armed = 0; w->il_ip = 0xFFFF;
    w->tinit = 0; w->scene.all_dirty = 1; w->pvalid = 0; w->tpending = 0;
    memset(w->dpage, 7, sizeof w->dpage);
    w->spr_newlatch = 0;
    w->a_r = w->a_w;                                    /* el sonido pendiente era del estado anterior */
    w->save_wr++;                                       /* la partida (SRAM) puede haber cambiado */
    return 0;
}
