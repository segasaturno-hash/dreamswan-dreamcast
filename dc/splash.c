/* DreamSwan - pantalla de arranque. La imagen (4:3) ocupa toda la pantalla, en 640x480 o en 240p. */
#include <kos.h>
#include "splash.h"
#include "gpu.h"
#include "osd.h"

#define SW 512
#define SH 384
extern const uint16_t splash_img[];

static pvr_ptr_t vram;
static pvr_poly_hdr_t hdr;

void splash_load(void) {
    vram = pvr_mem_malloc(SW * SW * 2);                 /* las texturas de la PVR son potencias de 2: 512x512, solo se rellenan 384 filas */
    if (!vram) return;
    pvr_txr_load(splash_img, vram, SW * SH * 2);
    pvr_poly_cxt_t cx;
    pvr_poly_cxt_txr(&cx, PVR_LIST_TR_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED, SW, SW, vram, PVR_FILTER_BILINEAR);
    cx.depth.comparison = PVR_DEPTHCMP_ALWAYS; cx.depth.write = PVR_DEPTHWRITE_DISABLE; cx.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr, &cx);
}

void splash_draw(float alpha) {
    if (!vram) return;
    if (alpha < 0) alpha = 0;
    if (alpha > 1) alpha = 1;
    const float sc = gpu_lowres() ? 0.5f : 1.0f;
    gpu_emit_hdr(&hdr);
    gpu_emit_quad(0, 0, 640 * sc, 480 * sc, 0, 0, 1.0f, (float)SH / SW, ((uint32_t)(alpha * 255.0f) << 24) | 0x00FFFFFF);
}

void splash_free(void) {
    if (vram) pvr_mem_free(vram);
    vram = 0;
}
