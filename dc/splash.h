/* DreamSwan - imagen de la pantalla de arranque (512x384 RGB565 en dc/splash_img.c, textura PVR de 512x512). */
#ifndef WSDC_SPLASH_H
#define WSDC_SPLASH_H
void splash_load(void);              /* sube la imagen a la VRAM (tras gpu_init y cada cambio de modo de video) */
void splash_draw(float alpha);       /* a pantalla completa en la lista TR; alpha 0..1 */
void splash_free(void);
#endif
