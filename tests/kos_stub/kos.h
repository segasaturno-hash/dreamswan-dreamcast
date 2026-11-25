/* KOS simulado: solo lo que usa dc/gpu.c. Registra el estado de la PVR para que tests/test_gpu.c lo rasterice.
 * Los valores de las constantes siguen a KallistiOS (pvr.h) donde importa: formato de textura = bits 27..29, paleta 4bpp = bits 21+. */
#ifndef KOS_STUB_H
#define KOS_STUB_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>

typedef void *pvr_ptr_t;
typedef int pvr_list_t;
#define PVR_LIST_OP_POLY 0
#define PVR_LIST_PT_POLY 4
#define PVR_LIST_TR_POLY 2
#define PVR_BINSIZE_0  0
#define PVR_BINSIZE_16 16
#define PVR_PAL_ARGB4444 1
#define PVR_TXRFMT_RGB565      (1u << 27)
#define PVR_TXRFMT_PAL4BPP     (5u << 27)
#define PVR_TXRFMT_NONTWIDDLED (1u << 26)
#define PVR_TXRFMT_4BPP_PAL(x) ((uint32_t)(x) << 21)
#define PVR_FILTER_NEAREST 0
#define PVR_DEPTHCMP_ALWAYS 7
#define PVR_DEPTHWRITE_DISABLE 1
#define PVR_CULLING_NONE 0
#define PVR_CMD_VERTEX     0xE0000000u
#define PVR_CMD_VERTEX_EOL 0xF0000000u
#define PVR_PT_ALPHA_REF 0x011C
#define PVR_SET(reg, val) ((void)(reg), (void)(val))

typedef struct { int opb_sizes[5]; int vertex_buf_size, dma_enabled, fsaa_enabled, autosort_disabled, opb_overflow_count; } pvr_init_params_t;
typedef struct { struct { int comparison, write; } depth; struct { int culling; } gen; int list; uint32_t txrfmt; int w, h; pvr_ptr_t ptr; int filter, textured; } pvr_poly_cxt_t;
typedef struct { int list; uint32_t txrfmt; int w, h; pvr_ptr_t ptr; int filter, textured; uint32_t pad[8]; } pvr_poly_hdr_t;
typedef struct { uint32_t flags; float x, y, z, u, v; uint32_t argb, oargb; } pvr_vertex_t;   /* 32 bytes, como en KOS */

int pvr_init(pvr_init_params_t *p);
void pvr_shutdown(void);
void pvr_set_pal_format(int f);
void pvr_set_pal_entry(int i, uint32_t v);
pvr_ptr_t pvr_mem_malloc(size_t n);
void pvr_mem_free(pvr_ptr_t p);
void pvr_poly_cxt_col(pvr_poly_cxt_t *c, pvr_list_t list);
void pvr_poly_cxt_txr(pvr_poly_cxt_t *c, pvr_list_t list, uint32_t fmt, int w, int h, pvr_ptr_t ptr, int filter);
void pvr_poly_compile(pvr_poly_hdr_t *h, const pvr_poly_cxt_t *c);
void pvr_txr_load(const void *src, pvr_ptr_t dst, uint32_t n);
void sq_cpy(void *dst, const void *src, int n);
void pvr_wait_render_done(void);
void pvr_wait_ready(void);
void pvr_scene_begin(void);
void pvr_scene_finish(void);
void pvr_list_begin(pvr_list_t l);
void pvr_list_finish(void);
int pvr_prim(void *data, int size);

/* --- registro para el test --- */
typedef struct { int list; pvr_poly_hdr_t hdr; pvr_vertex_t v[4]; } kstub_quad_t;
extern kstub_quad_t kstub_quads[];
extern int kstub_nquads;
extern uint16_t kstub_pal[1024];
extern int kstub_errors;     /* usos incorrectos de la API detectados por el stub */
#endif
