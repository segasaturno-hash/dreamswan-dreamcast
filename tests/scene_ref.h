/* Rasterizador de referencia del render por escena (compartido por test_scene y test_window).
 * Lee SOLO el atlas 4bpp twiddled (formato PVR/KOS) y la paleta ARGB4444 de la escena y aplica las ventanas
 * pixel a pixel desde los campos de la banda, sin usar el recorte por rectangulos de dc/clip.h. */
#ifndef WSDC_SCENE_REF_H
#define WSDC_SCENE_REF_H
#include "../core/ws.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t atlas[2][32768];                    /* "VRAM" de los atlas A y B: 256x256 a 4bpp */

/* --- twiddle copiado de KallistiOS (pvr_texture.c) --- */
#define TWIDTAB(x) ( (x&1)|((x&2)<<1)|((x&4)<<2)|((x&8)<<3)|((x&16)<<4)| \
                     ((x&32)<<5)|((x&64)<<6)|((x&128)<<7)|((x&256)<<8)|((x&512)<<9) )
#define TWIDOUT(x, y) ( TWIDTAB((y)) | (TWIDTAB((x)) << 1) )

/* Carga de referencia: imagen lineal 4bpp (bytes con 2 pixeles) -> twiddled, exactamente como pvr_txr_load_ex */
__attribute__((unused)) static void kos_load_4bpp(const uint8_t *src, uint8_t *dst, int w, int h) {
    int min = w < h ? w : h, mask = min - 1;
    uint16_t *vtex = (uint16_t *)dst;
    for (int y = 0; y < h; y += 2)
        for (int x = 0; x < w; x += 2)
            vtex[TWIDOUT((x & mask) / 2, (y & mask) / 2) + (x / min + y / min) * min * min / 4] =
                (src[(x + y * w) >> 1] & 15) | ((src[(x + (y + 1) * w) >> 1] & 15) << 4) |
                ((src[(x + y * w) >> 1] >> 4) << 8) | ((src[(x + (y + 1) * w) >> 1] >> 4) << 12);
}

static int tex4(int ab, int x, int y) {
    const uint16_t *a = (const uint16_t *)atlas[ab];
    uint16_t v = a[TWIDOUT(x >> 1, y >> 1)];
    return (v >> (((x & 1) ? 8 : 0) + ((y & 1) ? 4 : 0))) & 15;
}

static uint16_t c565(uint16_t argb4444) {
    int r = (argb4444 >> 8) & 15, g = (argb4444 >> 4) & 15, b = argb4444 & 15;
    return (uint16_t)(((r * 31 / 15) << 11) | ((g * 63 / 15) << 5) | (b * 31 / 15));
}

static void sync_atlas(const ws_t *w, const ws_scene_t *sc) {
    uint8_t t32[32];
    if (sc->all_dirty) {
        for (int t = 0; t < 1024; t++) { ws_tile_encode_pvr4(w, t, t32); memcpy(atlas[0] + ws_tile_pvr_offset(t), t32, 32); }
    } else {
        for (int i = 0; i < sc->ndirty; i++) { int t = sc->dirty[i]; ws_tile_encode_pvr4(w, t, t32); memcpy(atlas[0] + ws_tile_pvr_offset(t), t32, 32); }
    }
    for (int i = 0; i < sc->ndirtyB; i++) {              /* atlas B: solo lo que el frame reescribio a mitad de imagen */
        int t = sc->dirtyB[i];
        ws_tile_encode_pvr4(w, 1024 + t, t32); memcpy(atlas[1] + ws_tile_pvr_offset(t), t32, 32);
    }
}

/* ventana: mode 0 = sin ventana, 1 = solo dentro, 2 = solo fuera; win = {izq, arr, der, abajo} inclusivos */
static int win_ok(int mode, const uint8_t *win, int x, int y) {
    if (!mode) return 1;
    int in = x >= win[0] && x <= win[2] && y >= win[1] && y <= win[3];
    return mode == 1 ? in : !in;
}

/* dibuja un quad 8x8 en `row` (una linea) si cruza la linea y; wmode/win recortan por pixel */
static void put_quad(uint16_t *row, int y, const ws_quad_t *q, int bank, const uint16_t *pal, int wmode, const uint8_t *win) {
    int py = y - q->y;
    if (py < 0 || py >= 8) return;
    int sy = (q->flip & 2) ? 7 - py : py;
    int ab = q->tile >> 10, tl = q->tile & 1023;
    int ax = (tl & 31) * 8, ay = (tl >> 5) * 8;
    for (int px = 0; px < 8; px++) {
        int x = q->x + px;
        if (x < 0 || x >= WS_W) continue;
        if (!win_ok(wmode, win, x, y)) continue;
        int sx = (q->flip & 1) ? 7 - px : px;
        uint16_t e = pal[bank * 16 + tex4(ab, ax + sx, ay + sy)];
        if ((e >> 12) == 0) continue;               /* alpha 0: punch-through descarta */
        row[x] = c565(e);
    }
}

static void raster_scene(const ws_scene_t *sc, uint16_t *out /* WS_STRIDE x WS_H, solo lineas < sw_from */) {
    for (int bi = 0; bi < sc->nbands; bi++) {
        const ws_band_t *b = &sc->band[bi];
        for (int y = b->y0; y < b->y1; y++) {
            uint16_t *row = out + y * WS_STRIDE;
            for (int x = 0; x < WS_W; x++) row[x] = b->bgc;
            if (b->layers & 1)
                for (int p = 0; p < 16; p++)
                    for (int i = b->bg_first[p]; i < b->bg_first[p + 1]; i++) put_quad(row, y, &sc->quads[i], p, sc->pal, 0, 0);
            for (int pass = 0; pass < 3; pass++) {        /* 0: sprites tras FG, 1: FG, 2: sprites sobre FG */
                if (pass == 1) {
                    if (b->layers & 2)
                        for (int p = 0; p < 16; p++)
                            for (int i = b->fg_first[p]; i < b->fg_first[p + 1]; i++) put_quad(row, y, &sc->quads[i], 16 + p, sc->pal, b->fgwin, b->fgw);
                    continue;
                }
                if (!(b->layers & 4)) continue;
                for (int i = 0; i < b->spr_count; i++) {
                    const ws_quad_t *q = &sc->spr[b->spr_first + i];
                    if (((q->flip & 4) != 0) != (pass == 2)) continue;
                    put_quad(row, y, q, 16 + q->pal, sc->pal, b->sprwin ? ((q->flip & 8) ? 2 : 1) : 0, b->sprw);
                }
            }
        }
    }
}

#endif
