/* wsdc - frontend Dreamcast (KallistiOS + PVR).
 * Render por hardware: el nucleo describe cada frame como una escena (quads de tiles y sprites) y dc/gpu.c la
 * envia a la PVR con un atlas de tiles 4bpp en VRAM. El framebuffer por software solo se usa de respaldo.
 * Orden por frame: ws_run_visible -> gpu_upload -> envio de la escena -> ws_run_vblank, asi la PVR dibuja
 * mientras se emula el vblank.
 * Flujo: explorador de ROMs (dc/ui.c) -> juego; L+R+START abre el menu de pausa. */
#include <kos.h>
#include <arch/rtc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include "../core/ws.h"
#include "gpu.h"
#include "osd.h"
#include "audio.h"
#include "input.h"
#include "ui.h"
#include "save.h"
#include "state.h"

KOS_INIT_FLAGS(INIT_DEFAULT);
#ifdef WSDC_ROMDISK
extern uint8 romdisk[];
KOS_INIT_ROMDISK(romdisk);
#endif

#ifdef WS_DCPROF
uint64_t ws_prof_ns(void) { return timer_ns_gettime64(); }
extern uint64_t ws_prof_acc[4];
#endif

static ws_t *g_ws;

/* ------------------------------------------------------------------ carga de ROM */

static const char *base_name(const char *p) { const char *s = strrchr(p, '/'); return s ? s + 1 : p; }

static void apply_orientation(void) {
    int vertical = g_ws && ws_is_vertical(g_ws);
    gpu_set_rotation(!vertical ? GPU_ROT_NONE : g_set.rot_ccw ? GPU_ROT_CCW : GPU_ROT_CW);
}

/* ROMs de mas de 8 MB (Beat Mania, 16 MB) no caben enteras: el nucleo guarda una cache de bancos de 64 KB (~7 MB) y
 * los que faltan se leen del disco cuando el juego los mapea. El fichero queda abierto mientras dure el juego. */
#define PAGED_FROM (8l << 20)
static file_t g_romf = FILEHND_INVALID;
static uint32_t g_rom_pad;                 /* relleno 0xFF al principio de la imagen (ROM no potencia de 2) */
static int disc_bank(void *ctx, uint32_t bank, uint8_t *dst) {
    (void)ctx;
    long off = (long)bank * 65536 - (long)g_rom_pad, from = off < 0 ? -off : 0, n = 65536 - from;
    if (from) memset(dst, 0xFF, from < 65536 ? (size_t)from : 65536);
    if (n <= 0) return 0;
    uint64_t t0 = timer_us_gettime64();
    if (fs_seek(g_romf, off + from, SEEK_SET) < 0 || fs_read(g_romf, dst + from, (size_t)n) != n) return -1;
    printf("wsdc: banco %02lX del disco en %llu ms\n", (unsigned long)bank, (unsigned long long)(timer_us_gettime64() - t0) / 1000);
    return 0;
}

static int start_core(const char *nm, const uint8_t *id, size_t id_len, long n);

/* Nucleo nuevo; .wsc = consola Color aunque la cabecera diga mono (hay juegos solo-Color con ese bit a 0). */
static ws_t *new_core(const char *nm) {
    ws_t *w = ws_create();
    char ext[8] = "";
    const char *dot = strrchr(nm, '.');
    if (dot) { snprintf(ext, sizeof ext, "%s", dot); char *semi = strchr(ext, ';'); if (semi) *semi = 0; }   /* "X.WSC;1" */
    if (w && !strcasecmp(ext, ".wsc")) ws_set_force_color(w, 1);
    return w;
}

static int load_rom_paged(const char *path, file_t f, long n) {
    const char *nm = base_name(path);
    ui_loading(nm, 300);
    g_romf = f;
    g_rom_pad = (uint32_t)(ws_rom_alloc_size((size_t)n) - (size_t)n);
    g_ws = new_core(nm);
    int r = -1, slots = 0;
    for (slots = 112; g_ws && slots >= 16 && r; slots -= 8) r = ws_load_rom_paged(g_ws, (size_t)n, slots, disc_bank, NULL);
    /* identificador para la VMU: CRC del ultimo MB (leer los 16 MB enteros tardaria mucho en un CD) */
    uint8_t *id = r ? NULL : memalign(32, 1 << 20);
    if (r || !id || fs_seek(f, n - (1 << 20), SEEK_SET) < 0 || fs_read(f, id, 1 << 20) != (1 << 20)) {
        free(id);
        if (g_ws) { ws_destroy(g_ws); g_ws = NULL; }
        fs_close(f); g_romf = FILEHND_INVALID;
        ui_message("Error", TR("Not enough memory for this ROM", "No hay memoria para la ROM"), 1, NULL);
        return 0;
    }
    ui_loading(nm, 1000);
    printf("wsdc: ROM paginada, cache de %d bancos (%d KB), %lu leidos al arrancar\n", slots + 8, (slots + 8) * 64, (unsigned long)ws_rom_misses(g_ws));
    int ok = start_core(nm, id, 1 << 20, n);
    free(id);
    return ok;
}

/* Lee la ROM directamente en el bufer que se queda el nucleo (sin segunda copia) y con barra de progreso. */
static int load_rom(const char *path) {
    const char *nm = base_name(path);
    audio_attach(NULL);
    for (int i = 0; i < 8; i++) ui_loading(nm, 0);            /* da tiempo a que la AICA suene en silencio */
    /* fs_read de KOS directo (no stdio): fread pasa por un bufer de 1 KB y el disco acaba leyendose sector a sector */
    file_t f = fs_open(path, O_RDONLY);
    if (f == FILEHND_INVALID) { ui_message("Error", TR("Cannot open the file", "No se puede abrir el fichero"), 1, NULL); return 0; }
    long n = (long)fs_total(f);
    if (n < 0x10000 || n > (16 << 20)) { fs_close(f); ui_message("Error", TR("Not a WonderSwan ROM", "No parece una ROM de WonderSwan"), 1, NULL); return 0; }
    size_t cap = ws_rom_alloc_size((size_t)n);
    /* el nucleo anterior suelta su ROM antes: con ROMs grandes no caben dos a la vez */
    if (g_ws) { save_detach(); ws_destroy(g_ws); g_ws = NULL; }
    if (g_romf != FILEHND_INVALID) { fs_close(g_romf); g_romf = FILEHND_INVALID; }
    if (n > PAGED_FROM) return load_rom_paged(path, f, n);
    uint8_t *buf = memalign(32, cap);   /* alineado: KOS solo lee varios sectores de golpe a bufer alineado a 32 */
    if (!buf) { fs_close(f); ui_message("Error", TR("Not enough memory for this ROM", "No hay memoria para la ROM"), 1, NULL); return 0; }
    memset(buf, 0xFF, cap - (size_t)n);
    uint8_t *dst = buf + (cap - (size_t)n);
    long done = 0;
    uint64_t t0 = timer_ms_gettime64();
    while (done < n) {
        long chunk = n - done > 262144 ? 262144 : n - done;
        ssize_t r = fs_read(f, dst + done, (size_t)chunk);
        if (r <= 0) break;
        done += r;
        ui_loading(nm, (int)(done * 1000 / n));
    }
    fs_close(f);
    printf("wsdc: leidos %ld KB en %llu ms\n", done >> 10, (unsigned long long)(timer_ms_gettime64() - t0));
    if (done != n) { free(buf); ui_message("Error", TR("Read error", "Lectura incompleta"), 1, NULL); return 0; }
    g_ws = new_core(nm);
    if (!g_ws || ws_load_rom_owned(g_ws, buf, cap)) {
        free(buf); ws_destroy(g_ws); g_ws = NULL;
        ui_message("Error", TR("Invalid ROM or out of memory", "ROM no válida o sin memoria"), 1, NULL);
        return 0;
    }
    return start_core(nm, dst, (size_t)n, n);
}

/* Lo comun tras cargar: partida y estados de la VMU (el juego se identifica por el CRC32 de id), reloj, escena... */
static int start_core(const char *nm, const uint8_t *id, size_t id_len, long n) {
    {   /* titulo = nombre sin etiquetas */
        char title[64];
        snprintf(title, sizeof title, "%s", nm);
        char *cut = strpbrk(title, "([");                 /* "(J) [!]..." fuera */
        if (cut) *cut = 0;
        else { char *dot = strrchr(title, '.'); if (dot && (!strcasecmp(dot, ".ws") || !strcasecmp(dot, ".wsc"))) *dot = 0; }   /* sin etiquetas: quitar solo la extension (hay nombres con "Mr. ...") */
        for (int i = (int)strlen(title) - 1; i >= 0 && title[i] == ' '; i--) title[i] = 0;
        save_attach(g_ws, id, id_len, title);
        save_load();
        state_attach(g_ws, save_file_id(), title);   /* estados guardados: ranuras de este juego */
    }
    ws_set_rtc_base(g_ws, (uint32_t)rtc_unix_secs());   /* RTC del cartucho con la hora de la consola */
    ws_set_scene_mode(g_ws, 1);
    ws_set_scene_band_limit(g_ws, 64);   /* parallax por lineas: ~47 bandas en Makaimura; con 32 caia a software */
    ws_set_scene_tile_merge(g_ws, n > PAGED_FROM);   /* Beat Mania: sin esto la cancion va casi entera por software */
    gpu_reset();
    apply_orientation();
    audio_attach(g_ws);
    printf("wsdc: %s (%ld KB, %s, %s)\n", nm, n >> 10, ws_is_color(g_ws) ? "color" : "mono",
           ws_is_vertical(g_ws) ? "vertical" : "horizontal");
    return 1;
}

/* ------------------------------------------------------------------ juego */

typedef struct {
    uint64_t t0, wait;          /* inicio del periodo y tiempo esperando a la PVR */
    int emu, vid, under;
    char line[64];
} stats_t;
static stats_t st;

static uint64_t g_hint_until;          /* aviso "manten START" al empezar un juego */
static const char *g_msg;              /* aviso de la VMU (cargada, guardada, error) */
static uint64_t g_msg_until;

/* Un juego acaba de guardar y aun no tiene partida en la VMU: preguntar antes de ocupar bloques. */
static void ask_vmu(void) {
    if (!save_needs_answer()) return;
    char m2[64];
    snprintf(m2, sizeof m2, TR("Copy it to the VMU? (%d blocks)", "¿Copiarla a la VMU? (%d bloques)"), save_blocks());
    audio_pause(1);
    save_answer(ui_ask(TR("Game saved", "Partida guardada"), TR("This game saved its progress.", "El juego ha guardado la partida."), m2, g_ws));
    audio_pause(0);
}

static void msg_check(void) {
    const char *m = save_take_message();
    if (m) { g_msg = m; g_msg_until = timer_us_gettime64() + 3000000; }
}

static void draw_osd(void) {
    if (g_msg && timer_us_gettime64() < g_msg_until) {
        int w = osd_text_w(g_msg);
        osd_rect(320 - w / 2 - 10, 40, 320 + w / 2 + 10, 40 + OSD_CH + 6, 0xC0000000);
        osd_text_c(320, 43, 0xFFFFE070, g_msg);
    }
    if (timer_us_gettime64() < g_hint_until) {
        const char *h = TR("Menu: hold START (or L+R+START)", "Menú: mantén START (o L+R+START)");
        int w = osd_text_w(h);
        osd_rect(320 - w / 2 - 10, 438, 320 + w / 2 + 10, 438 + OSD_CH + 6, 0xB0000000);
        osd_text_c(320, 441, 0xFFFFFFFF, h);
    }
    if (!g_set.show_fps) return;
    int w = osd_text_w(st.line);
    osd_rect(8, 6, 8 + w + 12, 6 + OSD_CH + 4, 0x90000000);
    osd_text(14, 8, 0xFFFFFF60, st.line);
}

static void stats_tick(uint64_t now) {
    uint64_t dt = now - st.t0;
    if (dt < 1000000) return;
    int emu10 = (int)((uint64_t)st.emu * 10000000ull / dt);
    int cpu = 100 - (int)(st.wait * 100 / dt);
    if (cpu < 0) cpu = 0;
    st.under += audio_underruns();
    snprintf(st.line, sizeof st.line, "%d.%d FPS  %d img  CPU %d%%%s", emu10 / 10, emu10 % 10,
             (int)((uint64_t)st.vid * 1000000ull / dt), cpu, st.under ? "  audio!" : "");
    printf("[st] emu %d vid %d cpu %d%% under %d rate %d\n", st.emu, st.vid, cpu, st.under, audio_rate_now());
#ifdef WS_DCPROF
    if (st.emu) printf("[pr] cpu %llu scene %llu snd %llu us/f\n", (unsigned long long)(ws_prof_acc[0] / 1000 / st.emu),
                       (unsigned long long)(ws_prof_acc[1] / 1000 / st.emu), (unsigned long long)(ws_prof_acc[2] / 1000 / st.emu));
    memset(ws_prof_acc, 0, sizeof ws_prof_acc);
#endif
    st.t0 = now; st.wait = 0; st.emu = st.vid = st.under = 0;
}

/* Envia el frame (escena del nucleo + texto). upload = hay escena nueva que subir. */
static void present(int upload) {
    uint64_t a = timer_us_gettime64();
    gpu_wait_render();
    uint64_t b = timer_us_gettime64();
    if (upload) gpu_upload(g_ws);
    uint64_t c = timer_us_gettime64();
    gpu_frame_begin();
    uint64_t d = timer_us_gettime64();
    st.wait += (b - a) + (d - c);
    gpu_frame_game(g_ws);
    gpu_frame_tr();
    osd_frame();
    draw_osd();
    gpu_frame_end();
    st.vid++;
}

static int run_game(void) {
    const uint64_t frame_us = (uint64_t)(1000000.0 / WS_FPS);
    uint64_t next = timer_us_gettime64();
    st.t0 = next; st.wait = 0; st.emu = st.vid = st.under = 0; st.line[0] = 0;
    strcpy(st.line, "...");
    pad_t pad;
    int vertical = ws_is_vertical(g_ws);
    int st_frames = 0, st_tap = 0;      /* START: corto = START del juego (al soltar), largo = menu */
    g_hint_until = timer_us_gettime64() + 5000000;
    msg_check();                         /* "Partida cargada de la VMU" / "No hay VMU" */
    for (;;) {
        input_read(&pad);
        int start_now = pad.present && (pad.held & CONT_START);
        int long_start = 0;
        if (start_now) { if (++st_frames >= 45) { long_start = 1; st_frames = 0; } }   /* ~0,75 s */
        else { if (st_frames > 0) st_tap = 6; st_frames = 0; }
        save_poll();
        if (save_needs_answer()) { ask_vmu(); next = timer_us_gettime64(); }
        msg_check();
        if (input_menu_combo(&pad) || long_start) {
            st_frames = 0; st_tap = 0; g_hint_until = 0;
            save_flush();                              /* al abrir el menu la partida queda en la VMU */
            ask_vmu();
            msg_check();
            audio_pause(1);
            int r = ui_pause(g_ws, vertical);
            audio_pause(0);
            if (r == PM_RESET) { ws_reset(g_ws); ws_set_scene_mode(g_ws, 1); ws_set_scene_band_limit(g_ws, 64); gpu_reset(); }
            if (r == PM_STATE_SAVE || r == PM_STATE_LOAD) {
                int ok = 1;
                const char *m = r == PM_STATE_SAVE ? state_save(ui_state_slot) : state_load(ui_state_slot, &ok);
                if (r == PM_STATE_LOAD && ok) gpu_reset();      /* paleta y tiles se vuelven a subir */
                g_msg = m; g_msg_until = timer_us_gettime64() + 3000000;
            }
            if (r == PM_GAME_SAVE) { const char *m = save_force(); if (m) { g_msg = m; g_msg_until = timer_us_gettime64() + 3000000; } }
            if (r == PM_BROWSER || r == PM_EXIT) return r;
            next = timer_us_gettime64();
            st.t0 = next; st.wait = 0; st.emu = st.vid = 0;
            continue;
        }
        uint64_t now = timer_us_gettime64();
        int due = 0;
        /* La WonderSwan va a 75.47 Hz y la TV a 60/50: unos refrescos llevan 1 frame de emulacion y otros 2.
         * Tope de 3 para no entrar en espiral si vamos tarde. */
        while (next <= now && due < 3) { due++; next += frame_us; }
        if (next + 4 * frame_us < now) next = now;
        if (!due) { present(0); audio_poll(); stats_tick(timer_us_gettime64()); continue; }   /* vsync sin frame nuevo */

#ifdef WSDC_REPLAY
        /* misma secuencia de botones que tests/regress.c y dc/bench.c, por frame emulado (medidas repetibles) */
        { extern uint16_t bench_script(int f); static int fr; ws_set_input(g_ws, bench_script(fr)); fr += due; }
#else
        {
            /* START no pasa directo: si se mantiene es el menu. Una pulsacion corta llega al juego al soltar (6 frames). */
            uint16_t k = input_to_ws(&pad, gpu_rotation(), g_set.swap_ab) & ~WS_START;
            if (st_tap > 0) { k |= WS_START; st_tap--; }
            ws_set_input(g_ws, k);
        }
#endif
        for (int i = 0; i < due - 1; i++) {            /* frames intermedios: se emulan sin render */
            ws_set_skip_render(g_ws, 1);
            ws_run_frame(g_ws);
            audio_poll();
        }
        ws_set_skip_render(g_ws, 0);
        ws_run_visible(g_ws);
        present(1);
        ws_run_vblank(g_ws);
        audio_poll();
        st.emu += due;
        stats_tick(timer_us_gettime64());
    }
}

#if defined(WS_DCPROF)
/* Calibracion: 10 M vueltas de "dt; bf" (2 ciclos por vuelta en una SH4 real a 200 MHz = 100 ms). */
static void calibrate(void) {
    uint64_t a = timer_us_gettime64();
    uint32_t n = 10000000;
    __asm__ volatile("1: dt %0\n\tbf 1b" : "+r"(n) : : "t");
    uint64_t b = timer_us_gettime64();
    printf("[cal] 10M vueltas dt/bf: %llu us (SH4 real ~100000)\n", (unsigned long long)(b - a));
    static volatile uint32_t mem[8];
    uint32_t t, *pm = (uint32_t *)mem;
    n = 10000000; a = timer_us_gettime64();
    __asm__ volatile("1: mov.l @%1,%2\n\tadd #1,%2\n\tdt %0\n\tbf 1b" : "+r"(n), "+r"(pm), "=&r"(t) : : "t", "memory");
    b = timer_us_gettime64();
    printf("[cal] 10M vueltas carga+add+dt/bf: %llu us\n", (unsigned long long)(b - a));
    n = 10000000; a = timer_us_gettime64();
    __asm__ volatile("1: mov.l %2,@%1\n\tadd #1,%2\n\tdt %0\n\tbf 1b" : "+r"(n), "+r"(pm), "+r"(t) : : "t", "memory");
    b = timer_us_gettime64();
    printf("[cal] 10M vueltas escritura+add+dt/bf: %llu us\n", (unsigned long long)(b - a));
    n = 10000000; a = timer_us_gettime64();
    __asm__ volatile("1: add #1,%2\n\tadd #1,%2\n\tadd #1,%2\n\tadd #1,%2\n\tdt %0\n\tbf 1b" : "+r"(n), "+r"(pm), "+r"(t) : : "t");
    b = timer_us_gettime64();
    printf("[cal] 10M vueltas 4 add+dt/bf: %llu us\n", (unsigned long long)(b - a));
}
#endif

int main(int argc, char **argv) {
    (void)argc; (void)argv;
#ifdef WS_DCPROF
    calibrate();
#endif
#ifdef WSDC_BENCH
    { extern void bench_main(void); bench_main(); for (;;) thd_sleep(1000); }
#endif
    ui_settings_load();            /* opciones guardadas en la VMU (si el usuario las guardo) */
#ifdef WSDC_SHOTPAUSE
    g_set.vmu_save = VMU_NEVER;    /* capturas automaticas: que no pregunte por la VMU */
#endif
#ifdef WSDC_TESTSET
    g_set.lang = 1; g_set.view = WSDC_TESTSET;   /* pruebas: espanol y un modo de pantalla concreto */
#endif
    gpu_init();                    /* inicia la PVR con sus parametros propios (no llamar a pvr_init_defaults) */
    gpu_set_view(g_set.view);
    osd_init();
    if (g_set.lowres) { g_set.lowres = 0; ui_set_video(1); }   /* KOS arranca en 640x480: pasar a 240p */
    audio_init();
    ui_splash(3000);               /* pantalla de arranque DreamSwan, 3 s (A/B/START la saltan) */
#ifdef WSDC_AMPTEST
    for (int v = 1; v >= 0; v--) {      /* '&' junto a '¢' en 240p y en 480 */
        if (g_set.lowres != v) ui_set_video(v);
        for (int i = 0; i < 360; i++) ui_message("Marie & Elie  vs  cent \xC2\xA2", "AT&T & Co. -- 100\xC2\xA2 -- Caf\xC3\xA9", 0, NULL);
    }
#endif
#ifdef WSDC_CREDITS_SHOT
    ui_credits(NULL);              /* prueba: ensenar los creditos nada mas arrancar */
#endif
#ifdef WSDC_SAVETEST
#ifndef WSDC_SEED
#define WSDC_SEED 3
#endif
    /* Prueba del guardado en Flycast: 1 = escribe un patron en la SRAM y lo guarda en la VMU;
     * 2 = (otro arranque) carga la partida y comprueba el patron byte a byte. */
    if (load_rom("/rd/game.ws")) {
        if (WSDC_SAVETEST == 1) {
            for (int i = 0; i < 4096; i++) ws_poke(g_ws, 0x10000 + i, (uint8_t)(i * 7 + WSDC_SEED));
            uint64_t t0 = timer_ms_gettime64();
            save_flush();                                     /* la escritura va en segundo plano... */
            printf("[savetest] el juego sigue tras %llu ms\n", (unsigned long long)(timer_ms_gettime64() - t0));
            save_detach();                                    /* ...y al salir se espera a que acabe */
            const char *m = save_take_message();
            printf("[savetest] patron escrito: %s\n", m ? m : "sin mensaje");
        } else {
            const char *m = save_take_message();
            int bad = 0;
            for (int i = 0; i < 4096; i++) bad += ws_peek(g_ws, 0x10000 + i) != (uint8_t)(i * 7 + WSDC_SEED);
            printf("[savetest] %s: %s, %d bytes distintos\n", m ? m : "sin mensaje", bad ? "FALLO" : "OK", bad);
        }
    }
    for (;;) thd_sleep(1000);
#endif
#ifdef WSDC_STATETEST
    /* Estados en la Dreamcast. 1: juega 600 frames, guarda en la ranura 1 (memoria + VMU), sigue 300 (hash H1),
     * carga desde memoria y repite los 300 (debe dar H1). 2 (otro arranque): carga desde la VMU y repite (H1 otra vez). */
    {
        extern uint16_t bench_script(int f);
        if (load_rom("/rd/game.ws")) {
            const int N = 600, M = 300;
            int ok;
            uint32_t h;
#define STHASH(H) do { static int16_t ab[8192 * 2]; H = 2166136261u; \
                for (int i = N; i < N + M; i++) { ws_set_input(g_ws, bench_script(i)); ws_run_frame(g_ws); \
                    int got = ws_audio_read(g_ws, ab, 8192); const uint8_t *b = (const uint8_t *)ab; \
                    for (int q = 0; q < got * 4; q++) { H ^= b[q]; H *= 16777619u; } } \
                for (int r = 0; r < 8; r++) { H ^= ws_reg(g_ws, r); H *= 16777619u; } \
                for (uint32_t a = 0; a < 65536; a++) { H ^= ws_peek(g_ws, a); H *= 16777619u; } } while (0)
            if (WSDC_STATETEST == 1) {
                for (int i = 0; i < N; i++) { ws_set_input(g_ws, bench_script(i)); ws_run_frame(g_ws); }
                uint64_t t0 = timer_us_gettime64();
                const char *m = state_save(0);
                printf("[statetest] guardar: %s (%llu us)\n", m, (unsigned long long)(timer_us_gettime64() - t0));
                ws_audio_clear(g_ws);       /* sonido acumulado de los 600 frames (no se leyo): no es parte del estado */
                uint32_t h1; STHASH(h1);
                t0 = timer_us_gettime64();
                m = state_load(0, &ok);
                printf("[statetest] cargar de memoria: %s (%llu us)\n", m, (unsigned long long)(timer_us_gettime64() - t0));
                STHASH(h);
                printf("[statetest] H1 %08lx, tras cargar %08lx: %s\n", (unsigned long)h1, (unsigned long)h, h == h1 ? "IGUAL" : "DISTINTO");
                save_detach();                                      /* espera a la escritura de la VMU */
                const char *vm = save_take_message();
                printf("[statetest] VMU: %s\n", vm ? vm : "(sin mensaje)");
            } else {
                uint64_t t0 = timer_us_gettime64();
                const char *m = state_load(0, &ok);
                printf("[statetest] cargar de la VMU: %s (%llu ms)\n", m, (unsigned long long)(timer_us_gettime64() - t0) / 1000);
                STHASH(h);
                printf("[statetest] tras cargar de la VMU: %08lx\n", (unsigned long)h);
            }
#undef STHASH
        }
        for (;;) thd_sleep(1000);
    }
#endif
    char path[400];                /* /cd/ + nombre largo (Rock Ridge hasta ~180 bytes, FAT hasta 255) */
    int first = 1;
    for (;;) {
        int single = first && ui_single_rom(path, sizeof path);
        first = 0;
        if (single) {
            /* disco de un solo juego (crear-disco.bat del kit): directo al juego; "Cargar otra ROM" abre el explorador */
            if (!load_rom(path)) continue;
        } else if (!ui_browser(path, sizeof path, g_ws)) {
            if (g_ws) { ui_wait_release(g_ws); audio_pause(0); }
        } else if (!load_rom(path)) {
            continue;
        }
        if (!g_ws) continue;
        ui_wait_release(NULL);
        int r = run_game();
        if (r == PM_EXIT) break;
        audio_pause(1);
    }
    if (g_ws) save_detach();
    audio_shutdown();
    ws_destroy(g_ws);
    gpu_shutdown();
    arch_menu();
    return 0;
}
