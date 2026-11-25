#include "kos.h"
#include <stdlib.h>
#include <stdio.h>
#define MAXQ 40000
kstub_quad_t kstub_quads[MAXQ];
int kstub_nquads, kstub_errors;
uint16_t kstub_pal[1024];
static uint8_t arena[1 << 20] __attribute__((aligned(32)));
static size_t arena_used;
static int cur_list = -1, in_scene, nv;
static pvr_poly_hdr_t cur_hdr; static int have_hdr;
static pvr_vertex_t vv[4];
#define ERR(...) do { printf("KOS-STUB: " __VA_ARGS__); printf("\n"); kstub_errors++; } while (0)

int pvr_init(pvr_init_params_t *p) { (void)p; return 0; }
void pvr_shutdown(void) {}
void pvr_set_pal_format(int f) { (void)f; }
void pvr_set_pal_entry(int i, uint32_t v) { if (i < 0 || i >= 1024) ERR("pal %d", i); else kstub_pal[i] = (uint16_t)v; }
pvr_ptr_t pvr_mem_malloc(size_t n) {
    size_t a = (n + 31) & ~31u;
    if (arena_used + a > sizeof arena) { ERR("sin VRAM"); return NULL; }
    void *p = arena + arena_used; arena_used += a; return p;
}
void pvr_mem_free(pvr_ptr_t p) { (void)p; }
void pvr_poly_cxt_col(pvr_poly_cxt_t *c, pvr_list_t l) { memset(c, 0, sizeof *c); c->list = l; }
void pvr_poly_cxt_txr(pvr_poly_cxt_t *c, pvr_list_t l, uint32_t f, int w, int h, pvr_ptr_t p, int fl) {
    memset(c, 0, sizeof *c); c->list = l; c->txrfmt = f; c->w = w; c->h = h; c->ptr = p; c->filter = fl; c->textured = 1;
}
void pvr_poly_compile(pvr_poly_hdr_t *h, const pvr_poly_cxt_t *c) {
    memset(h, 0, sizeof *h); h->list = c->list; h->txrfmt = c->txrfmt; h->w = c->w; h->h = c->h; h->ptr = c->ptr; h->filter = c->filter; h->textured = c->textured;
    if (c->depth.comparison != PVR_DEPTHCMP_ALWAYS || c->depth.write != PVR_DEPTHWRITE_DISABLE) ERR("estado de profundidad sin fijar");
}
static int in_arena(const void *p, size_t n) { return (const uint8_t *)p >= arena && (const uint8_t *)p + n <= arena + sizeof arena; }
void pvr_txr_load(const void *src, pvr_ptr_t dst, uint32_t n) {
    if (!in_arena(dst, n)) { ERR("pvr_txr_load fuera de VRAM"); return; }
    if (((uintptr_t)src & 3) || ((uintptr_t)dst & 31)) ERR("pvr_txr_load: alineacion src=%p dst=%p", src, dst);
    memcpy(dst, src, n);
}
void sq_cpy(void *dst, const void *src, int n) {
    if (!in_arena(dst, n)) { ERR("sq_cpy fuera de VRAM"); return; }
    if (((uintptr_t)dst & 31) || ((uintptr_t)src & 31) || (n & 31)) ERR("sq_cpy: alineacion dst=%p src=%p n=%d", dst, src, n);
    memcpy(dst, src, n);
}
void pvr_wait_render_done(void) {}
void pvr_wait_ready(void) {}
void pvr_scene_begin(void) { kstub_nquads = 0; in_scene = 1; have_hdr = 0; nv = 0; }
void pvr_scene_finish(void) { in_scene = 0; }
void pvr_list_begin(pvr_list_t l) { if (!in_scene) ERR("lista fuera de escena"); cur_list = l; have_hdr = 0; nv = 0; }
void pvr_list_finish(void) { if (nv) ERR("lista cerrada con tira incompleta"); cur_list = -1; }
int pvr_prim(void *data, int size) {
    if (cur_list < 0) { ERR("pvr_prim fuera de lista"); return -1; }
    if (size != (int)sizeof(pvr_vertex_t)) {
        if (size != (int)sizeof(pvr_poly_hdr_t)) ERR("pvr_prim: tamano %d desconocido", size);
        if (nv) ERR("cabecera en mitad de una tira");
        cur_hdr = *(pvr_poly_hdr_t *)data; have_hdr = 1;
        if (cur_hdr.list != cur_list) ERR("cabecera de lista %d enviada a la lista %d", cur_hdr.list, cur_list);
        return 0;
    }
    if (!have_hdr) { ERR("vertice sin cabecera"); return -1; }
    pvr_vertex_t *v = data;
    if (v->flags != PVR_CMD_VERTEX && v->flags != PVR_CMD_VERTEX_EOL) ERR("flags de vertice 0x%x", v->flags);
    if (nv >= 4) { ERR("tira de mas de 4 vertices"); nv = 0; }
    vv[nv++] = *v;
    if (v->flags == PVR_CMD_VERTEX_EOL) {
        if (nv != 4) ERR("tira de %d vertices", nv);
        else if (kstub_nquads < MAXQ) { kstub_quad_t *q = &kstub_quads[kstub_nquads++]; q->list = cur_list; q->hdr = cur_hdr; memcpy(q->v, vv, sizeof vv); }
        nv = 0;
    } else if (nv == 4) { ERR("4 vertices sin EOL"); nv = 0; }
    return 0;
}
