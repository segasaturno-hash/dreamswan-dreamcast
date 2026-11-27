/* wsdc - proyeccion de coordenadas WonderSwan (224x144) a la pantalla de 640x480, con rotacion opcional para juegos
 * verticales y varios tamanos (ajustada, original x1/x2, completa). C puro, sin KOS: lo usan dc/gpu.c y tests/test_proj.c. */
#ifndef WSDC_PROJ_H
#define WSDC_PROJ_H

#define GPU_ROT_NONE 0        /* horizontal */
#define GPU_ROT_CW   1        /* vertical, giro de 90 grados en sentido horario */
#define GPU_ROT_CCW  2        /* vertical, giro de 90 grados en sentido antihorario */

#define VIEW_FIT  0           /* lo mas grande posible manteniendo la proporcion (640x411 / 308x480) */
#define VIEW_X1   1           /* resolucion original, pixel a pixel (224x144) */
#define VIEW_X2   2           /* original x2 (448x288), pixeles exactos */
#define VIEW_FULL 3           /* estirada a toda la pantalla (640x480) */
#define VIEW_SAFE 4           /* tele de tubo: lo mas grande posible dentro del 90 % central (zona segura del overscan) */
#define VIEW_COUNT 5
#define SAFE_AREA 0.9f

#define PROJ_W 224.0f
#define PROJ_H 144.0f
#define SCR_W 640.0f
#define SCR_H 480.0f

typedef struct { int rot; float sx, sy, ox, oy; } proj_t;

/* Prepara la proyeccion para una rotacion, un tamano y una pantalla de sw x sh (640x480 o 320x240 en 240p).
 * Si x2 no cabe (240p), se queda en x1. */
static inline void proj_make_scr(proj_t *p, int rot, int view, float sw, float sh) {
    float w = rot == GPU_ROT_NONE ? PROJ_W : PROJ_H;        /* tamano de la imagen ya girada */
    float h = rot == GPU_ROT_NONE ? PROJ_H : PROJ_W;
    float sx, sy;
    if (view == VIEW_X2 && (2.0f * w > sw || 2.0f * h > sh)) view = VIEW_X1;
    switch (view) {
    case VIEW_X1: sx = sy = 1.0f; break;
    case VIEW_X2: sx = sy = 2.0f; break;
    case VIEW_FULL: sx = sw / w; sy = sh / h; break;
    case VIEW_SAFE: { float a = SAFE_AREA * sw / w, b = SAFE_AREA * sh / h; sx = sy = a < b ? a : b; } break;
    default: { float a = sw / w, b = sh / h; sx = sy = a < b ? a : b; } break;
    }
    p->rot = rot; p->sx = sx; p->sy = sy;
    p->ox = (sw - w * sx) * 0.5f; p->oy = (sh - h * sy) * 0.5f;
}
static inline void proj_make(proj_t *p, int rot, int view) { proj_make_scr(p, rot, view, SCR_W, SCR_H); }

static inline void proj_apply(const proj_t *p, float x, float y, float *X, float *Y) {
    float u, v;
    if (p->rot == GPU_ROT_NONE) { u = x; v = y; }
    else if (p->rot == GPU_ROT_CW) { u = PROJ_H - y; v = x; }
    else { u = y; v = PROJ_W - x; }
    *X = p->ox + u * p->sx; *Y = p->oy + v * p->sy;
}

/* Compatibilidad: proyeccion "ajustada" (la que usan las pruebas). */
static inline void ws_project(int rot, float x, float y, float *sx, float *sy) {
    proj_t p; proj_make(&p, rot, VIEW_FIT); proj_apply(&p, x, y, sx, sy);
}

#endif
