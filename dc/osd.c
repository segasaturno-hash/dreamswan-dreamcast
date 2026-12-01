/* wsdc - texto en pantalla. La fuente de la BIOS (bfont, ISO-8859-1) se pinta una vez en una textura ARGB4444 de
 * 512x128 (42 columnas x 5 filas de 12x24) y cada letra es un quad. El color sale del vertice (modulate).
 * Los menus se maquetan siempre en coordenadas de 640x480. En 240p (320x240) todo se dibuja a la mitad con una
 * segunda textura de 256x64: la fuente reducida 2x2 promediando el alfa (letras de 6x12 suavizadas, nitidas a 1:1). */
#include "osd.h"
#include "gpu.h"
#include <string.h>

#define TW 512
#define TH 128
#define COLS (TW / OSD_CW)

static pvr_ptr_t font_vram, half_vram;
static pvr_poly_hdr_t hdr_font, hdr_half, hdr_rect;
static int cur;                /* 0 ninguna, 1 fuente, 2 rectangulo */
static float sc = 1.0f;        /* 1 en 640x480, 0.5 en 320x240 */

/* Hueco del atlas para un codigo Latin-1: 32..126 -> 0..94, 160..255 -> 95..190; el resto -> '?' */
static int slot(int c) {
    if (c >= 32 && c <= 126) return c - 32;
    if (c >= 160 && c <= 255) return 95 + c - 160;
    return '?' - 32;
}

static void set_state(pvr_poly_cxt_t *cx) {
    cx->depth.comparison = PVR_DEPTHCMP_ALWAYS; cx->depth.write = PVR_DEPTHWRITE_DISABLE; cx->gen.culling = PVR_CULLING_NONE;
}

/* Se llama al arrancar y despues de cada cambio de modo de video (la PVR se reinicia y la VRAM se pierde). */
void osd_init(void) {
    static uint16_t buf[TW * TH] __attribute__((aligned(32)));
    static uint16_t half[(TW / 2) * (TH / 2)] __attribute__((aligned(32)));
    static int built;
    if (!built) {
        memset(buf, 0, sizeof buf);
        bfont_set_encoding(BFONT_CODE_ISO8859_1);
        for (int c = 32; c < 256; c++) {
            if (c > 126 && c < 160) continue;
            int s = slot(c);
            uint16_t *dst = buf + (s / COLS) * OSD_CH * TW + (s % COLS) * OSD_CW;
            bfont_draw_ex(dst, TW, 0xFFFF, 0x0000, 16, true, (uint32_t)c, false, false);
        }
        {   /* la '&' de la fuente de la BIOS parece un '¢': se dibuja una propia (12 x 13 pixeles) */
            static const char *const amp[13] = {
                "...XXXXX....", "..XXX.XXX...", "..XX...XX...", "..XX...XX...", "..XXX.XXX...", "...XXXXX....", "..XXXXX..XX.",
                ".XXX.XXX.XX.", ".XX...XXXXX.", ".XX....XXX..", ".XXX..XXXXX.", "..XXXXXXX.XX", "...XXXXX...X" };
            int s = slot('&');
            uint16_t *dst = buf + (s / COLS) * OSD_CH * TW + (s % COLS) * OSD_CW;
            for (int y = 0; y < OSD_CH; y++) for (int x = 0; x < OSD_CW; x++) dst[y * TW + x] = 0;
            for (int y = 0; y < 13; y++) for (int x = 0; x < 12; x++) if (amp[y][x] == 'X') dst[(y + 5) * TW + x] = 0xFFFF;
        }
        for (int y = 0; y < TH / 2; y++)                 /* reduccion 2x2: alfa medio, color blanco */
            for (int x = 0; x < TW / 2; x++) {
                const uint16_t *p = buf + y * 2 * TW + x * 2;
                int a = (p[0] >> 12) + (p[1] >> 12) + (p[TW] >> 12) + (p[TW + 1] >> 12);
                half[y * (TW / 2) + x] = (uint16_t)(((a + 2) / 4) << 12 | 0x0FFF);
            }
        built = 1;
    }
    font_vram = pvr_mem_malloc(sizeof buf);
    pvr_txr_load(buf, font_vram, sizeof buf);
    half_vram = pvr_mem_malloc(sizeof half);
    pvr_txr_load(half, half_vram, sizeof half);
    sc = gpu_lowres() ? 0.5f : 1.0f;

    pvr_poly_cxt_t cx;
    pvr_poly_cxt_txr(&cx, PVR_LIST_TR_POLY, PVR_TXRFMT_ARGB4444 | PVR_TXRFMT_NONTWIDDLED, TW, TH, font_vram, PVR_FILTER_NEAREST);
    set_state(&cx);
    pvr_poly_compile(&hdr_font, &cx);
    pvr_poly_cxt_txr(&cx, PVR_LIST_TR_POLY, PVR_TXRFMT_ARGB4444 | PVR_TXRFMT_NONTWIDDLED, TW / 2, TH / 2, half_vram, PVR_FILTER_NEAREST);
    set_state(&cx);
    pvr_poly_compile(&hdr_half, &cx);
    pvr_poly_cxt_col(&cx, PVR_LIST_TR_POLY);
    set_state(&cx);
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
    int n = 0;
    if (cur != 1) { gpu_emit_hdr(sc < 1.0f ? &hdr_half : &hdr_font); cur = 1; }
    /* en 240p la textura reducida mide la mitad: las coordenadas de textura en pixeles se escalan igual */
    const float tw = TW * sc, th = TH * sc, cw = OSD_CW * sc, ch = OSD_CH * sc;
    const float X = x * sc, Y = y * sc;
    while (*p) {
        int c = next_char(&p);
        if (c != ' ') {
            int sl = slot(c);
            float u = (sl % COLS) * cw, v = (sl / COLS) * ch, gx = X + n * cw;
            gpu_emit_quad(gx, Y, gx + cw, Y + ch, u / tw, v / th, (u + cw) / tw, (v + ch) / th, argb);
        }
        n++;
    }
    return n * OSD_CW;
}

void osd_text_c(float cx, float y, uint32_t argb, const char *s) { osd_text(cx - osd_text_w(s) * 0.5f, y, argb, s); }

void osd_rect(float x0, float y0, float x1, float y1, uint32_t argb) {
    if (cur != 2) { gpu_emit_hdr(&hdr_rect); cur = 2; }
    gpu_emit_quad(x0 * sc, y0 * sc, x1 * sc, y1 * sc, 0, 0, 0, 0, argb);
}
