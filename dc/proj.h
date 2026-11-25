/* wsdc - proyeccion de coordenadas WonderSwan (224x144) a la pantalla de 640x480, con rotacion opcional para juegos verticales.
 * C puro, sin KOS: lo usa dc/gpu.c y lo prueba tests/test_proj.c. */
#ifndef WSDC_PROJ_H
#define WSDC_PROJ_H

#define GPU_ROT_NONE 0        /* horizontal: 640x411 (14:9), centrado en vertical */
#define GPU_ROT_CW   1        /* vertical, giro de 90 grados en sentido horario */
#define GPU_ROT_CCW  2        /* vertical, giro de 90 grados en sentido antihorario */

#define PROJ_W 224.0f
#define PROJ_H 144.0f

static inline void ws_project(int rot, float x, float y, float *sx, float *sy) {
    if (rot == GPU_ROT_NONE) {
        const float s = 640.0f / PROJ_W;
        *sx = x * s;
        *sy = (480.0f - PROJ_H * s) * 0.5f + y * s;
        return;
    }
    const float s = 480.0f / PROJ_W;                              /* la imagen girada es de 144x224: ocupa los 480 de alto */
    const float x0 = (640.0f - PROJ_H * s) * 0.5f;                /* centrada en horizontal */
    if (rot == GPU_ROT_CW) { *sx = x0 + (PROJ_H - y) * s; *sy = x * s; }
    else                   { *sx = x0 + y * s;            *sy = (PROJ_W - x) * s; }
}

#endif
