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
#define VIEW_COUNT 4

#define PROJ_W 224.0f
#define PROJ_H 144.0f
#define SCR_W 640.0f
#define SCR_H 480.0f

typedef struct { int rot; float sx, sy, ox, oy; } proj_t;

/* Prepara la proyeccion para una rotacion y un tamano. */
static inline void proj_make(proj_t *p, int rot, int view) {
    float w = rot == GPU_ROT_NONE ? PROJ_W : PROJ_H;        /* tamano de la imagen ya girada */
    float h = rot == GPU_ROT_NONE ? PROJ_H : PROJ_W;
    float sx, sy;
    switch (view) {
    case VIEW_X1: sx = sy = 1.0f; break;
    case VIEW_X2: sx = sy = 2.0f; break;
    case VIEW_FULL: sx = SCR_W / w; sy = SCR_H / h; break;
    default: { float a = SCR_W / w, b = SCR_H / h; sx = sy = a < b ? a : b; } break;
    }
    p->rot = rot; p->sx = sx; p->sy = sy;
    p->ox = (SCR_W - w * sx) * 0.5f; p->oy = (SCR_H - h * sy) * 0.5f;
}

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
