/* wsdc - reparto de la zona visible de una capa con ventana en rectangulos disjuntos.
 * C puro, sin KOS: lo usa dc/gpu.c y lo prueba tests/test_clip.c por fuerza bruta contra la regla pixel a pixel. */
#ifndef WSDC_CLIP_H
#define WSDC_CLIP_H

#include <stdint.h>

#ifndef WS_W
#define WS_W 224
#endif

typedef struct { int x0, y0, x1, y1; } clip_rect_t;     /* [x0,x1) x [y0,y1) */

static inline int clip_min(int a, int b) { return a < b ? a : b; }
static inline int clip_max(int a, int b) { return a > b ? a : b; }

/* mode: 0 = sin ventana, 1 = solo dentro, 2 = solo fuera. win = {izq, arr, der, abajo}, INCLUSIVOS.
 * La region se limita a las lineas [by0, by1) y a la pantalla. Devuelve cuantos rectangulos hay en out (0..4). */
static inline int clip_regions(int mode, const uint8_t win[4], int by0, int by1, clip_rect_t out[4]) {
    int n = 0;
    if (by0 >= by1) return 0;
    int l = win[0], t = win[1], r = win[2], b = win[3];
    int empty = (l > r) || (t > b);
    if (mode == 0 || (mode == 2 && empty)) {
        out[n++] = (clip_rect_t){ 0, by0, WS_W, by1 };
        return n;
    }
    if (mode == 1) {
        if (empty) return 0;
        clip_rect_t c = { l, clip_max(t, by0), clip_min(r + 1, WS_W), clip_min(b + 1, by1) };
        if (c.x0 < c.x1 && c.y0 < c.y1) out[n++] = c;
        return n;
    }
    /* fuera de una ventana no vacia: arriba, centro izquierda, centro derecha, abajo (disjuntos) */
    int ya = clip_min(by1, t), yb = clip_max(by0, b + 1);
    int m0 = clip_max(by0, t), m1 = clip_min(by1, b + 1);
    if (by0 < ya) out[n++] = (clip_rect_t){ 0, by0, WS_W, ya };
    if (m0 < m1) {
        int lx = clip_min(l, WS_W), rx = clip_min(r + 1, WS_W);
        if (lx > 0) out[n++] = (clip_rect_t){ 0, m0, lx, m1 };
        if (rx < WS_W) out[n++] = (clip_rect_t){ rx, m0, WS_W, m1 };
    }
    if (yb < by1) out[n++] = (clip_rect_t){ 0, yb, WS_W, by1 };
    return n;
}

#endif
