/* wsdc - nucleo WonderSwan portable (C99). Sin dependencias de plataforma. */
#ifndef WSDC_CORE_H
#define WSDC_CORE_H

#include <stdint.h>
#include <stddef.h>

#define WS_W 224
#define WS_H 144
#define WS_STRIDE 256            /* ancho del framebuffer: textura PVR de 256 px */
#define WS_FPS 75.47
#define WS_AUDIO_RING 8192       /* tramas estereo en el anillo (potencia de 2) */

/* Mascara de botones (ws_set_input) */
enum {
    WS_X1 = 1 << 0, WS_X2 = 1 << 1, WS_X3 = 1 << 2, WS_X4 = 1 << 3,
    WS_Y1 = 1 << 4, WS_Y2 = 1 << 5, WS_Y3 = 1 << 6, WS_Y4 = 1 << 7,
    WS_START = 1 << 8, WS_A = 1 << 9, WS_B = 1 << 10
};

/* ---- Escena para render por hardware (PVR) ----
 * El nucleo describe cada frame como bandas de lineas con quads de tiles (ya agrupados por paleta) y sprites.
 * Las paletas van en formato ARGB4444 de PVR: bancos 0..15 opacos (BG) y 16..31 con el color 0 transparente
 * (FG y sprites; en mono solo las paletas con bit 2). Los tiles viven en un atlas 4bpp twiddled de 256x256
 * (32x32 tiles): ws_tile_pvr_offset() da el offset en bytes y ws_tile_encode_pvr4() los 32 bytes del tile.
 * Un segundo atlas B (mismo formato) guarda la version nueva de los tiles que el juego reescribe a mitad de frame:
 * las bandas posteriores a la reescritura los referencian como 1024+t, y el atlas A mantiene el estado de inicio de frame. */
#define WS_SCENE_MAX_BANDS 144          /* maximo posible: una banda por linea */
#define WS_SCENE_MAX_QUADS 18432        /* cota demostrable con 144 bandas (2 capas) */
#define WS_SCENE_MAX_SPR   2048

typedef struct {
    int16_t x, y;            /* esquina superior izquierda en pantalla (puede salirse; recortar a la banda) */
    uint16_t tile;           /* 0..1023 = atlas A; 1024..2047 = atlas B (tile 1024+t, mismo hueco t) */
    uint8_t pal;             /* paleta 0..15 (sprites: 8..15) */
    uint8_t flip;            /* bit0 = H, bit1 = V; sprites: bit2 = por encima del FG, bit3 = ventana "fuera" (bit 12 del atributo) */
} ws_quad_t;

typedef struct {
    uint8_t y0, y1;          /* lineas [y0, y1) */
    uint8_t layers;          /* puerto 0x00: bit0 BG, bit1 FG, bit2 sprites */
    uint8_t lcd;             /* 0 = LCD apagado (pintar blanco) */
    uint16_t bgc;            /* color de fondo RGB565 */
    uint16_t bg_first[17];   /* BG: quads de la paleta p = quads[bg_first[p] .. bg_first[p+1]) */
    uint16_t fg_first[17];
    uint16_t spr_first, spr_count;   /* sprites de la banda, ya de atras hacia delante */
    /* Ventanas (puertos 0x08-0x0F), constantes en toda la banda; coordenadas INCLUSIVAS {izq, arr, der, abajo}.
     * fgwin: 0 = sin ventana, 1 = el FG solo se ve dentro, 2 = solo fuera. Izq > der o arr > abajo = ventana vacia.
     * sprwin: 0 = sin ventana; 1 = activa: cada sprite se ve dentro (flip bit3 = 0) o fuera (bit3 = 1). */
    uint8_t fgwin, sprwin;
    uint8_t fgw[4], sprw[4];
    uint8_t palset;          /* 0 = paleta del inicio del frame (pal), 1 = paleta cambiada a mitad de frame (palB) */
} ws_band_t;

typedef struct {
    int nbands;
    ws_band_t band[WS_SCENE_MAX_BANDS];
    int nquads;
    ws_quad_t quads[WS_SCENE_MAX_QUADS];
    int nspr;
    ws_quad_t spr[WS_SCENE_MAX_SPR];
    uint16_t pal[512];       /* ARGB4444, indice banco*16+color */
    /* Si el juego cambia la paleta a mitad de frame, la version nueva va en palB (bancos 32..63 de la PVR) y las bandas
     * siguientes llevan palset = 1. Un segundo cambio en el mismo frame cae al respaldo por software (sw_reason 3). */
    int has_palB;
    uint16_t palB[512];
    int sw_reason;           /* 0 ninguno, 1 desbordamiento de bandas/quads, 2 datos de tiles, 3 paleta */
    int sw_from;             /* a partir de esta linea el frame esta en el framebuffer por software (144 = ninguna) */
    int ndirty;              /* tiles cuyo atlas hay que (re)subir */
    int all_dirty;           /* 1 = subir todo el atlas */
    uint16_t dirty[1024];
    int ndirtyB;             /* tiles de la version B (atlas B) a subir este frame: ids de quad 1024 + t */
    uint16_t dirtyB[1024];
} ws_scene_t;

typedef struct ws ws_t;

ws_t *ws_create(void);
void ws_destroy(ws_t *w);

/* Copia la ROM. Devuelve 0 si OK. Detecta mono/color por el footer. */
int ws_load_rom(ws_t *w, const uint8_t *rom, size_t size);
/* Sin copia (para no tener la ROM dos veces en los 16 MB de la Dreamcast): reservar ws_rom_alloc_size(tamano) bytes,
 * leer la ROM AL FINAL del bufer, rellenar el principio con 0xFF y pasarlo; el nucleo se queda el bufer (free al destruir). */
size_t ws_rom_alloc_size(size_t size);
int ws_load_rom_owned(ws_t *w, uint8_t *buf, size_t alloc_size);
/* ROM paginada, para ROMs que no caben enteras (Beat Mania, 16 MB, en los 16 MB de la Dreamcast): el nucleo guarda
 * cache_banks bancos de 64 KB y pide los que falten a rd(ctx, banco, destino) (64 KB; 0 = ok). Los bancos son los de
 * la imagen rellenada a potencia de 2 (ws_rom_alloc_size): la ROM ocupa el final, el relleno del principio es 0xFF.
 * Un banco se pide al mapearlo (puertos C0-C3), nunca a mitad de una lectura. Minimo 16 huecos. */
typedef int (*ws_bank_reader)(void *ctx, uint32_t bank, uint8_t *dst);
int ws_load_rom_paged(ws_t *w, size_t size, int cache_banks, ws_bank_reader rd, void *ctx);
uint32_t ws_rom_misses(const ws_t *w);         /* bancos leidos con rd (fallos de la cache) */
void ws_reset(ws_t *w);

void ws_set_input(ws_t *w, uint16_t buttons);
void ws_run_frame(ws_t *w);
/* Frame partido: visible (lineas 0..143) y vblank (144..158). Con el modo escena activo, tras
 * ws_run_visible la escena esta lista: subir tiles/paleta y enviarla a la GPU antes de ws_run_vblank. */
void ws_run_visible(ws_t *w);
void ws_run_vblank(ws_t *w);
void ws_set_scene_mode(ws_t *w, int on);
/* Saltar el render de los frames siguientes (la emulacion sigue igual): para recuperar tiempo. */
void ws_set_skip_render(ws_t *w, int on);
/* Maximo de bandas por frame antes de caer al respaldo por software (1..144, por defecto 32). */
void ws_set_scene_band_limit(ws_t *w, int n);
/* Escena, no exacto: un tile reescrito en lineas seguidas (copia partida entre lineas) se junta en una version en vez de
 * pasar el frame a software. Las 1-3 lineas de la copia ven el tile entero. Beat Mania: 2658 -> 388 frames por software. */
void ws_set_scene_tile_merge(ws_t *w, int on);
const ws_scene_t *ws_scene(const ws_t *w);
const uint8_t *ws_tile_indices(const ws_t *w, int tile);   /* 8x8 indices de color de un tile (solo pruebas) */
size_t ws_tile_pvr_offset(int tile);
void ws_tile_encode_pvr4(const ws_t *w, int tile, uint8_t out[32]);

/* Framebuffer RGB565, WS_STRIDE x WS_H, alineado a 32 bytes. */
const uint16_t *ws_video(const ws_t *w);

/* Audio: estereo interleaved int16. ws_audio_read devuelve las tramas disponibles (<= max_frames). */
void ws_audio_set_rate(ws_t *w, int hz);   /* por defecto 44100 */
int ws_audio_read(ws_t *w, int16_t *out, int max_frames);
int ws_audio_avail(const ws_t *w);         /* tramas en el anillo */
void ws_audio_clear(ws_t *w);              /* descarta lo pendiente (al salir de una pausa) */

int ws_is_color(const ws_t *w);
/* Antes de ws_load_rom: emular la consola Color aunque la cabecera diga mono. Para ficheros .wsc: hay juegos solo
 * para Color con ese bit a 0 (Dicing Knight Period, Digimon Tamers Battle Spirit) que en mono avisan y no arrancan. */
void ws_set_force_color(ws_t *w, int on);
/* Hora del RTC del cartucho: segundos desde 1970 (hora local) en este momento; despues avanza con los frames. */
void ws_set_rtc_base(ws_t *w, uint32_t secs);
/* Diagnostico: cuantos opcodes sin implementar se han ejecutado y donde fue el primero. */
uint32_t ws_bad_opcodes(const ws_t *w, uint8_t *op, uint16_t *cs, uint16_t *ip);
int ws_is_vertical(const ws_t *w);

/* Guardado: SRAM o EEPROM del cartucho segun el tipo de la cabecera (NULL y size 0 si no hay) y EEPROM interna. */
uint8_t *ws_save_data(ws_t *w, size_t *size);
uint8_t *ws_ieeprom(ws_t *w, size_t *size);
/* Cambia cada vez que el juego escribe en su memoria de partida (SRAM, EEPROM del cartucho o EEPROM interna). */
uint32_t ws_save_counter(const ws_t *w);

/* Estados guardados (savestates), entre frames. ws_state_save con buf NULL devuelve el tamano necesario; devuelve los
 * bytes escritos (0 si no cabe). ws_state_load: 0 = ok, <0 = no es un estado (-1), otra version (-2), otra ROM (-3),
 * datos cortos o sobrantes (-4). Sin comprimir: eso lo hace el frontend. */
size_t ws_state_save(ws_t *w, uint8_t *buf, size_t cap);
int ws_state_load(ws_t *w, const uint8_t *buf, size_t len);

/* SRAM de cartucho (para guardar partidas). */
uint8_t *ws_sram(ws_t *w);
size_t ws_sram_size(const ws_t *w);

/* Solo para pruebas */
void ws_poke(ws_t *w, uint32_t addr, uint8_t v);
uint8_t ws_peek(ws_t *w, uint32_t addr);
uint16_t ws_reg(const ws_t *w, int idx);   /* 0..7 = AX CX DX BX SP BP SI DI */
void ws_out(ws_t *w, uint8_t port, uint8_t v);
uint8_t ws_port(const ws_t *w, uint8_t port);   /* valor guardado de un puerto (depuracion) */
uint16_t ws_flags(const ws_t *w);
uint64_t ws_icount(const ws_t *w);   /* instrucciones ejecutadas (solo con -DWS_PROFILE) */
void ws_test_run(ws_t *w, const uint8_t *code, int n, uint16_t regs[8], uint16_t *flags);

#endif
