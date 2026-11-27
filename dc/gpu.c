/* wsdc - backend PVR.
 *  - Atlas de tiles: textura 256x256 paletizada 4bpp twiddled (32x32 tiles), en VRAM. Solo se re-suben los tiles que cambian.
 *  - Paleta de la PVR en ARGB4444 (exacta para los 12 bits de WS): bancos 0..15 opacos (BG), 16..31 con color 0 transparente.
 *    Si el juego cambia la paleta a mitad de frame, la version nueva va en los bancos 32..63 (mismo reparto) y las bandas
 *    siguientes (palset = 1) usan esas cabeceras.
 *  - Lista OP: color de fondo (puerto 0x01) por banda y franja de respaldo. Lista PT (punch-through, orden de envio con
 *    depth ALWAYS y sin escritura de Z): BG, sprites de detras, FG, sprites de delante. El BG va en PT porque su color 0
 *    tambien es transparente (deja ver el color de fondo), con los bancos transparentes 16..31 como el FG.
 *  - Las lineas que el nucleo no pudo describir (sw_from..143) llegan como una textura RGB565 sin twiddle.
 *  - Lista TR para lo que va por encima (texto, menus): ver gpu_emit_* y dc/osd.c.
 *  - En la Dreamcast los vertices se escriben directamente en las store queues (Direct Rendering de KOS); con el KOS
 *    simulado de las pruebas (tests/kos_stub) se usa pvr_prim, que registra lo enviado. */
#include <kos.h>
#include <string.h>
#include <stdint.h>
#include "gpu.h"
#include "clip.h"
#include "proj.h"

#define VBUF_SIZE (1024 * 1024)

#ifndef PVR_PT_ALPHA_REF
#define PVR_PT_ALPHA_REF 0x011c                     /* referencia alpha del punch-through (KOS 2.2 no lo nombra) */
#endif

static pvr_ptr_t atlas_vram[2], strip_vram;                 /* atlas A (estado al inicio del frame) y B (tiles reescritos a mitad de frame) */
static uint8_t atlas_shadow[2][32768] __attribute__((aligned(32)));
static uint16_t last_pal[512], last_palB[512];
static int pal_valid, palB_valid;

static pvr_poly_hdr_t hdr_flat, hdr_strip, hdr_bg[2][2][16], hdr_pt[2][2][16];   /* [atlas][juego de paleta][banco] */
/* Cabecera activa: se vuelve a enviar solo cuando cambia (lista, atlas o banco de paleta). g_cur = -1 tras una cabecera ajena. */
static int g_pt, g_pal, g_ps, g_cur = -1;

/* Orientacion y tamano: toda la geometria del juego sale de vtx(), que proyecta con g_view. */
static int g_rot = GPU_ROT_NONE, g_viewmode = VIEW_FIT, g_lowres;
static float g_sw = 640.0f, g_sh = 480.0f;               /* pantalla: 640x480 o 320x240 (240p) */
static proj_t g_view;
static void view_update(void) { proj_make_scr(&g_view, g_rot, g_viewmode, g_sw, g_sh); }
void gpu_set_rotation(int rot) { g_rot = rot; view_update(); }
int gpu_rotation(void) { return g_rot; }
void gpu_set_view(int view) { g_viewmode = view; view_update(); }
int gpu_view(void) { return g_viewmode; }
int gpu_lowres(void) { return g_lowres; }

/* ---- envio de primitivas ---- */
#ifdef KOS_STUB_H
static inline void dr_begin(void) {}
void gpu_emit_hdr(const pvr_poly_hdr_t *h) { pvr_prim((void *)h, sizeof *h); }
static inline void emit_vtx(uint32_t flags, uint32_t argb, float x, float y, float u, float v) {
    pvr_vertex_t p;
    p.flags = flags; p.argb = argb; p.oargb = 0; p.z = 1.0f; p.u = u; p.v = v; p.x = x; p.y = y;
    pvr_prim(&p, sizeof p);
}
#else
static pvr_dr_state_t g_dr;
static inline void dr_begin(void) { pvr_dr_init(&g_dr); }
void gpu_emit_hdr(const pvr_poly_hdr_t *h) {
    uint32_t *d = (uint32_t *)pvr_dr_target(g_dr);
    const uint32_t *s = (const uint32_t *)h;
    d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = s[3]; d[4] = s[4]; d[5] = s[5]; d[6] = s[6]; d[7] = s[7];
    pvr_dr_commit(d);
}
static inline void emit_vtx(uint32_t flags, uint32_t argb, float x, float y, float u, float v) {
    pvr_vertex_t *p = pvr_dr_target(g_dr);
    p->flags = flags; p->x = x; p->y = y; p->z = 1.0f; p->u = u; p->v = v; p->argb = argb; p->oargb = 0;
    pvr_dr_commit(p);
}
#endif

void gpu_emit_quad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, uint32_t argb) {
    emit_vtx(PVR_CMD_VERTEX, argb, x0, y1, u0, v1);
    emit_vtx(PVR_CMD_VERTEX, argb, x0, y0, u0, v0);
    emit_vtx(PVR_CMD_VERTEX, argb, x1, y1, u1, v1);
    emit_vtx(PVR_CMD_VERTEX_EOL, argb, x1, y0, u1, v0);
}

static void set_state(pvr_poly_cxt_t *c) {
    c->depth.comparison = PVR_DEPTHCMP_ALWAYS;     /* painter's algorithm en orden de envio */
    c->depth.write = PVR_DEPTHWRITE_DISABLE;
    c->gen.culling = PVR_CULLING_NONE;
}

void gpu_init(void) {
    pvr_init_params_t p = {
        /* OP, OP_MOD, TR, TR_MOD, PT */
        .opb_sizes = { PVR_BINSIZE_16, PVR_BINSIZE_0, PVR_BINSIZE_16, PVR_BINSIZE_0, PVR_BINSIZE_16 },
        .vertex_buf_size = VBUF_SIZE,
        .dma_enabled = 0,
        .fsaa_enabled = 0,
        .autosort_disabled = 1,
        .opb_overflow_count = 4,
    };
    pvr_init(&p);
    PVR_SET(PVR_PT_ALPHA_REF, 0x80);               /* alpha de la paleta: 0x00 (transparente) / 0xFF (opaco) */
    pvr_set_pal_format(PVR_PAL_ARGB4444);
    view_update();

    atlas_vram[0] = pvr_mem_malloc(32768);
    atlas_vram[1] = pvr_mem_malloc(32768);
    strip_vram = pvr_mem_malloc(256 * 256 * 2);

    pvr_poly_cxt_t c;
    pvr_poly_cxt_col(&c, PVR_LIST_OP_POLY);
    set_state(&c);
    pvr_poly_compile(&hdr_flat, &c);

    for (int a = 0; a < 2; a++)
        for (int ps = 0; ps < 2; ps++)
            for (int b = 0; b < 16; b++) {
                pvr_poly_cxt_txr(&c, PVR_LIST_OP_POLY, PVR_TXRFMT_PAL4BPP | PVR_TXRFMT_4BPP_PAL(32 * ps + b),
                                 256, 256, atlas_vram[a], PVR_FILTER_NEAREST);
                set_state(&c);
                pvr_poly_compile(&hdr_bg[a][ps][b], &c);
                pvr_poly_cxt_txr(&c, PVR_LIST_PT_POLY, PVR_TXRFMT_PAL4BPP | PVR_TXRFMT_4BPP_PAL(32 * ps + 16 + b),
                                 256, 256, atlas_vram[a], PVR_FILTER_NEAREST);
                set_state(&c);
                pvr_poly_compile(&hdr_pt[a][ps][b], &c);
            }
    pvr_poly_cxt_txr(&c, PVR_LIST_OP_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED,
                     256, 256, strip_vram, PVR_FILTER_NEAREST);
    set_state(&c);
    pvr_poly_compile(&hdr_strip, &c);

    /* Tras un cambio de modo de video la VRAM y la paleta empiezan de cero: se resube lo que ya habia. */
    pvr_txr_load(atlas_shadow[0], atlas_vram[0], sizeof atlas_shadow[0]);
    pvr_txr_load(atlas_shadow[1], atlas_vram[1], sizeof atlas_shadow[1]);
    if (pal_valid) for (int i = 0; i < 512; i++) pvr_set_pal_entry(i, last_pal[i]);
    if (palB_valid) for (int i = 0; i < 512; i++) pvr_set_pal_entry(512 + i, last_palB[i]);
}

#ifndef KOS_STUB_H
/* Cambia entre 640x480 (por el cable: 480i en RGB/compuesto, 480p en VGA) y 320x240 (240p a 60 Hz en RGB/compuesto;
 * en VGA, lineas dobladas). La PVR se reinicia: hay que volver a crear lo que vive en VRAM (dc/osd.c tambien). */
void gpu_set_video(int lowres) {
    if (lowres == g_lowres) return;
    pvr_wait_render_done();
    gpu_shutdown();
    vid_set_mode(lowres ? DM_320x240 : DM_640x480, PM_RGB565);
    if (lowres && vid_mode && vid_mode->cable_type != CT_VGA && !(vid_mode->flags & VID_PAL)) {
        /* El 320x240 NTSC de KOS empieza la imagen en la linea 24 de 262: las ultimas lineas caen en el borrado
         * vertical (no se ven ni en una tele) y arriba sobra borde. Se sube 7 lineas para centrarla. */
        vid_mode_t m = *vid_mode;
        m.bitmapy -= 7; m.bordery1 -= 7; m.bordery2 -= 7;
        vid_set_mode_ex(&m);
    }
    g_lowres = lowres;
    g_sw = lowres ? 320.0f : 640.0f; g_sh = lowres ? 240.0f : 480.0f;
    gpu_init();
}
#endif

void gpu_shutdown(void) {
    pvr_mem_free(atlas_vram[0]);
    pvr_mem_free(atlas_vram[1]);
    pvr_mem_free(strip_vram);
    pvr_shutdown();
}

/* Tras cargar otra ROM: la paleta y el atlas se vuelven a subir enteros (el nucleo marca all_dirty). */
void gpu_reset(void) { pal_valid = 0; palB_valid = 0; }

/* No tocar texturas/paleta mientras la PVR dibuja el frame anterior: llamar antes de gpu_upload. */
void gpu_wait_render(void) { pvr_wait_render_done(); }

void gpu_upload(const ws_t *w) {
    const ws_scene_t *sc = ws_scene(w);

    if (sc->all_dirty) {
        for (int t = 0; t < 1024; t++) ws_tile_encode_pvr4(w, t, atlas_shadow[0] + ws_tile_pvr_offset(t));
        pvr_txr_load(atlas_shadow[0], atlas_vram[0], sizeof atlas_shadow[0]);
    } else {
        for (int i = 0; i < sc->ndirty; i++) {
            size_t off = ws_tile_pvr_offset(sc->dirty[i]);
            ws_tile_encode_pvr4(w, sc->dirty[i], atlas_shadow[0] + off);
            pvr_txr_load(atlas_shadow[0] + off, (pvr_ptr_t)((uintptr_t)atlas_vram[0] + off), 32);
        }
    }
    for (int i = 0; i < sc->ndirtyB; i++) {          /* atlas B: ids de quad 1024 + t, mismo hueco t */
        size_t off = ws_tile_pvr_offset(sc->dirtyB[i]);
        ws_tile_encode_pvr4(w, 1024 + sc->dirtyB[i], atlas_shadow[1] + off);
        pvr_txr_load(atlas_shadow[1] + off, (pvr_ptr_t)((uintptr_t)atlas_vram[1] + off), 32);
    }

    if (!pal_valid || memcmp(last_pal, sc->pal, sizeof last_pal)) {
        for (int i = 0; i < 512; i++) pvr_set_pal_entry(i, sc->pal[i]);
        memcpy(last_pal, sc->pal, sizeof last_pal);
        pal_valid = 1;
    }
    if (sc->has_palB && (!palB_valid || memcmp(last_palB, sc->palB, sizeof last_palB))) {
        for (int i = 0; i < 512; i++) pvr_set_pal_entry(512 + i, sc->palB[i]);
        memcpy(last_palB, sc->palB, sizeof last_palB);
        palB_valid = 1;
    }

    if (sc->sw_from < WS_H)
        sq_cpy((uint8_t *)strip_vram + sc->sw_from * 512, (const uint8_t *)ws_video(w) + sc->sw_from * 512,
               (WS_H - sc->sw_from) * 512);
}

static inline void vtx(uint32_t flags, uint32_t argb, float wx, float wy, float u, float v) {
    float x, y;
    proj_apply(&g_view, wx, wy, &x, &y);
    emit_vtx(flags, argb, x, y, u, v);
}

/* Rectangulo [x0,x1) x [y0,y1) en coordenadas WonderSwan, con textura u0..u1, v0..v1. */
static inline void quad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1) {
    vtx(PVR_CMD_VERTEX, 0xFFFFFFFF, x0, y1, u0, v1);
    vtx(PVR_CMD_VERTEX, 0xFFFFFFFF, x0, y0, u0, v0);
    vtx(PVR_CMD_VERTEX, 0xFFFFFFFF, x1, y1, u1, v1);
    vtx(PVR_CMD_VERTEX_EOL, 0xFFFFFFFF, x1, y0, u1, v0);
}

static inline void flat_quad(float x0, float y0, float x1, float y1, uint32_t argb) {
    vtx(PVR_CMD_VERTEX, argb, x0, y1, 0, 0);
    vtx(PVR_CMD_VERTEX, argb, x0, y0, 0, 0);
    vtx(PVR_CMD_VERTEX, argb, x1, y1, 0, 0);
    vtx(PVR_CMD_VERTEX_EOL, argb, x1, y0, 0, 0);
}

/* Un tile 8x8 recortado a un rectangulo [x0,x1) x [y0,y1) (ya limitado a la pantalla y a la banda). */
static inline void tile_quad_r(const ws_quad_t *q, const clip_rect_t *c) {
    int cx0 = q->x < c->x0 ? c->x0 : q->x, cx1 = q->x + 8 > c->x1 ? c->x1 : q->x + 8;
    int cy0 = q->y < c->y0 ? c->y0 : q->y, cy1 = q->y + 8 > c->y1 ? c->y1 : q->y + 8;
    if (cx0 >= cx1 || cy0 >= cy1) return;
    int sx0 = cx0 - q->x, sx1 = cx1 - q->x, sy0 = cy0 - q->y, sy1 = cy1 - q->y;
    int tu0 = (q->flip & 1) ? 8 - sx0 : sx0, tu1 = (q->flip & 1) ? 8 - sx1 : sx1;
    int tv0 = (q->flip & 2) ? 8 - sy0 : sy0, tv1 = (q->flip & 2) ? 8 - sy1 : sy1;
    int ab = q->tile >> 10, tl = q->tile & 1023;
    int ax = (tl & 31) * 8, ay = (tl >> 5) * 8;
    int key = (g_ps << 9) | (g_pt << 8) | (ab << 4) | g_pal;
    if (key != g_cur) { gpu_emit_hdr(g_pt ? &hdr_pt[ab][g_ps][g_pal] : &hdr_bg[ab][g_ps][g_pal]); g_cur = key; }
    const float k = 1.0f / 256.0f;
    quad(cx0, cy0, cx1, cy1, (ax + tu0) * k, (ay + tv0) * k, (ax + tu1) * k, (ay + tv1) * k);
}

/* Un tile 8x8 recortado a la banda [by0,by1) y a la pantalla. */
static inline void tile_quad(const ws_quad_t *q, int by0, int by1) {
    clip_rect_t c = { 0, by0, WS_W, by1 };
    tile_quad_r(q, &c);
}

/* Sprites de la banda. Con ventana de sprites cada sprite se recorta a "dentro" (flip bit3 = 0) o a "fuera" (bit3 = 1). */
static void draw_sprites(const ws_scene_t *sc, const ws_band_t *b, int over) {
    int nin = 0, nout = 0;
    clip_rect_t rin[4], rout[4];
    if (b->sprwin) {
        nin = clip_regions(1, b->sprw, b->y0, b->y1, rin);
        nout = clip_regions(2, b->sprw, b->y0, b->y1, rout);
    }
    for (int i = 0; i < b->spr_count; i++) {
        const ws_quad_t *q = &sc->spr[b->spr_first + i];
        if (((q->flip & 4) != 0) != over) continue;
        int bank = q->pal;                            /* 8..15 -> cabecera del banco 16+pal; hdr_pt[k] usa banco 16+k */
        g_pt = 1; g_pal = bank;
        if (!b->sprwin) tile_quad(q, b->y0, b->y1);
        else if (q->flip & 8) for (int k = 0; k < nout; k++) tile_quad_r(q, &rout[k]);
        else for (int k = 0; k < nin; k++) tile_quad_r(q, &rin[k]);
    }
}

static uint32_t rgb565_to_argb(uint16_t c) {
    uint32_t r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31;
    return 0xFF000000u | ((r << 3 | r >> 2) << 16) | ((g << 2 | g >> 4) << 8) | (b << 3 | b >> 2);
}

void gpu_frame_begin(void) {
    pvr_wait_ready();
    pvr_scene_begin();
}

void gpu_frame_game(const ws_t *w) {
    const ws_scene_t *sc = ws_scene(w);

    /* --- lista OP: fondo plano, BG por paleta y franja de respaldo --- */
    pvr_list_begin(PVR_LIST_OP_POLY); dr_begin(); g_cur = -1;
    for (int bi = 0; bi < sc->nbands; bi++) {
        const ws_band_t *b = &sc->band[bi];
        g_ps = b->palset;
        gpu_emit_hdr(&hdr_flat); g_cur = -1;
        flat_quad(0, b->y0, WS_W, b->y1, rgb565_to_argb(b->bgc));
    }
    if (sc->sw_from < WS_H) {
        gpu_emit_hdr(&hdr_strip); g_cur = -1;
        quad(0, sc->sw_from, WS_W, WS_H, 0.0f, sc->sw_from / 256.0f, WS_W / 256.0f, WS_H / 256.0f);
    }
    pvr_list_finish();

    /* --- lista PT: sprites detras del FG, FG, sprites delante --- */
    pvr_list_begin(PVR_LIST_PT_POLY); dr_begin(); g_cur = -1;
    for (int bi = 0; bi < sc->nbands; bi++) {
        const ws_band_t *b = &sc->band[bi];
        g_ps = b->palset;
        if (b->layers & 1)
            for (int p = 0; p < 16; p++) {
                if (b->bg_first[p + 1] == b->bg_first[p]) continue;
                g_pt = 1; g_pal = p;
                for (int i = b->bg_first[p]; i < b->bg_first[p + 1]; i++) tile_quad(&sc->quads[i], b->y0, b->y1);
            }
        if (b->layers & 4) draw_sprites(sc, b, 0);
        if (b->layers & 2) {
            clip_rect_t frc[4];                       /* region donde el FG se ve (ventana de la pantalla 2) */
            int nf = clip_regions(b->fgwin, b->fgw, b->y0, b->y1, frc);
            for (int p = 0; p < 16; p++) {
                if (b->fg_first[p + 1] == b->fg_first[p]) continue;
                g_pt = 1; g_pal = p;
                for (int i = b->fg_first[p]; i < b->fg_first[p + 1]; i++)
                    for (int k = 0; k < nf; k++) tile_quad_r(&sc->quads[i], &frc[k]);
            }
        }
        if (b->layers & 4) draw_sprites(sc, b, 1);
    }
    pvr_list_finish();
}

void gpu_frame_tr(void) { pvr_list_begin(PVR_LIST_TR_POLY); dr_begin(); }

void gpu_frame_end(void) { pvr_scene_finish(); }

void gpu_draw(const ws_t *w) {
    gpu_frame_begin();
    gpu_frame_game(w);
    gpu_frame_end();
}
