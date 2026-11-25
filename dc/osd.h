/* wsdc - texto y rectangulos en pantalla (lista TR de la PVR) con la fuente de la BIOS (12x24, ISO-8859-1).
 * Se llama entre gpu_frame_tr() y gpu_frame_end(). Coordenadas de pantalla 640x480. Los textos van en UTF-8. */
#ifndef WSDC_OSD_H
#define WSDC_OSD_H
#include <kos.h>
#include <stdint.h>

#define OSD_CW 12              /* ancho de un caracter */
#define OSD_CH 24              /* alto */

void gpu_emit_hdr(const pvr_poly_hdr_t *h);   /* dc/gpu.c */

void osd_init(void);
void osd_frame(void);          /* al abrir la lista TR: olvida la cabecera activa */
int osd_text(float x, float y, uint32_t argb, const char *s);        /* devuelve el ancho en pixeles */
int osd_text_w(const char *s);
void osd_text_c(float cx, float y, uint32_t argb, const char *s);    /* centrado en cx */
void osd_rect(float x0, float y0, float x1, float y1, uint32_t argb);
#endif
