/* wsdc - texto en pantalla. La fuente de la BIOS (bfont, ISO-8859-1) se pinta una vez en una textura ARGB4444 de
 * 512x128 (42 columnas x 5 filas de 12x24) y cada letra es un quad. El color sale del vertice (modulate). */
#include "osd.h"
#include "gpu.h"
#include <string.h>

#define TW 512
#define TH 128
#define COLS (TW / OSD_CW)

static pvr_ptr_t font_vram;
static pvr_poly_hdr_t hdr_font, hdr_rect;
static int cur;                /* 0 ninguna, 1 fuente, 2 rectangulo */

/* Hueco del atlas para un codigo Latin-1: 32..126 -> 0..94, 160..255 -> 95..190; el resto -> '?' */
static int slot(int c) {
    if (c >= 32 && c <= 126) return c - 32;
    if (c >= 160 && c <= 255) return 95 + c - 160;
    return '?' - 32;
}

void osd_init(void) {
    static uint16_t buf[TW * TH] __attribute__((aligned(32)));
    memset(buf, 0, sizeof buf);
    bfont_set_encoding(BFONT_CODE_ISO8859_1);
    for (int c = 32; c < 256; c++) {
        if (c > 126 && c < 160) continue;
        int s = slot(c);
        uint16_t *dst = buf + (s / COLS) * OSD_CH * TW + (s % COLS) * OSD_CW;
        bfont_draw_ex(dst, TW, 0xFFFF, 0x0000, 16, true, (uint32_t)c, false, false);
    }
    font_vram = pvr_mem_malloc(sizeof buf);
    pvr_txr_load(buf, font_vram, sizeof buf);

    pvr_poly_cxt_t cx;
    pvr_poly_cxt_txr(&cx, PVR_LIST_TR_POLY, PVR_TXRFMT_ARGB4444 | PVR_TXRFMT_NONTWIDDLED, TW, TH, font_vram, PVR_FILTER_NEAREST);
    cx.depth.comparison = PVR_DEPTHCMP_ALWAYS; cx.depth.write = PVR_DEPTHWRITE_DISABLE; cx.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_font, &cx);
    pvr_poly_cxt_col(&cx, PVR_LIST_TR_POLY);
    cx.depth.comparison = PVR_DEPTHCMP_ALWAYS; cx.depth.write = PVR_DEPTHWRITE_DISABLE; cx.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_rect, &cx);
}

void osd_frame(void) { cur = 0; }

/* Siguiente caracter Latin-1 de una cadena UTF-8 (las secuencias de 3-4 bytes salen como '?'). */
static int next_char(const unsigned char **ps) {
    const unsigned char *s = *ps;
    int c = *s++;
    if (c >= 0xC0 && c < 0xE0 && (*s & 0xC0) == 0x80) { c = ((c & 0x1F) << 6) | (*s++ & 0x3F); }
    else if (c >= 0xE0) { while ((*s & 0xC0) == 0x80) s++; c = '?'; }
    else if (c >= 0x80) c = '?';
    *ps = s;
    return c;
}

int osd_text_w(const char *s) {
    const unsigned char *p = (const unsigned char *)s;
    int n = 0;
    while (*p) { next_char(&p); n++; }
    return n * OSD_CW;
}

int osd_text(float x, float y, uint32_t argb, const char *s) {
    const unsigned char *p = (const unsigned char *)s;
    float x0 = x;
    if (cur != 1) { gpu_emit_hdr(&hdr_font); cur = 1; }
    const float ku = 1.0f / TW, kv = 1.0f / TH;
    while (*p) {
        int c = next_char(&p);
        if (c != ' ') {
            int sl = slot(c), u = (sl % COLS) * OSD_CW, v = (sl / COLS) * OSD_CH;
            gpu_emit_quad(x, y, x + OSD_CW, y + OSD_CH, u * ku, v * kv, (u + OSD_CW) * ku, (v + OSD_CH) * kv, argb);
        }
        x += OSD_CW;
    }
    return (int)(x - x0);
}

void osd_text_c(float cx, float y, uint32_t argb, const char *s) { osd_text(cx - osd_text_w(s) * 0.5f, y, argb, s); }

void osd_rect(float x0, float y0, float x1, float y1, uint32_t argb) {
    if (cur != 2) { gpu_emit_hdr(&hdr_rect); cur = 2; }
    gpu_emit_quad(x0, y0, x1, y1, 0, 0, 0, 0, argb);
}
