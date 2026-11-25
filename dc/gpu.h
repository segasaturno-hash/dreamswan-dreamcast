/* wsdc - backend de render por hardware (PVR). Consume la escena del nucleo. */
#ifndef WSDC_GPU_H
#define WSDC_GPU_H
#include "../core/ws.h"
#include "proj.h"

void gpu_init(void);
void gpu_reset(void);          /* tras cargar otra ROM: fuerza a resubir la paleta */
/* Espera a que la PVR acabe el frame anterior (antes de gpu_upload). */
void gpu_wait_render(void);
/* Sube tiles sucios, paleta y la franja de respaldo por software. */
void gpu_upload(const ws_t *w);
/* Frame en partes: begin (espera al TA y abre la escena), game (listas OP y PT con la escena del nucleo),
 * tr (abre la lista translucida para texto/menus: usar gpu_emit_*), end (cierra la escena). */
void gpu_frame_begin(void);
void gpu_frame_game(const ws_t *w);
void gpu_frame_tr(void);
void gpu_frame_end(void);
/* Todo junto, sin lista TR (lo usan las pruebas). */
void gpu_draw(const ws_t *w);
/* Primitivas sueltas en coordenadas de pantalla (640x480) para la lista abierta. Para las cabeceras:
 * void gpu_emit_hdr(const pvr_poly_hdr_t *h), declarada en dc/osd.h (necesita los tipos de kos.h). */
void gpu_emit_quad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, uint32_t argb);
/* Orientacion de salida (GPU_ROT_NONE / GPU_ROT_CW / GPU_ROT_CCW) para juegos verticales. */
void gpu_set_rotation(int rot);
int gpu_rotation(void);
/* Tamano de la imagen: VIEW_FIT / VIEW_X1 / VIEW_X2 / VIEW_FULL (proj.h). */
void gpu_set_view(int view);
int gpu_view(void);
/* Modo de video: 0 = 640x480, 1 = 320x240 (240p). Reinicia la PVR: despues hay que llamar a osd_init(). */
void gpu_set_video(int lowres);
int gpu_lowres(void);
void gpu_shutdown(void);
#endif
