/* wsdc - backend de render por hardware (PVR). Consume la escena del nucleo. */
#ifndef WSDC_GPU_H
#define WSDC_GPU_H
#include "../core/ws.h"
#include "proj.h"

void gpu_init(void);
/* Sube tiles sucios, paleta y la franja de respaldo por software (espera a que la PVR acabe el frame anterior). */
void gpu_upload(const ws_t *w);
/* Envia la escena a la PVR (bloquea hasta el siguiente refresco si el TA no esta listo). */
void gpu_draw(const ws_t *w);
/* Orientacion de salida (GPU_ROT_NONE / GPU_ROT_CW / GPU_ROT_CCW) para juegos verticales. */
void gpu_set_rotation(int rot);
int gpu_rotation(void);
void gpu_shutdown(void);
#endif
