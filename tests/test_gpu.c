/* Prueba de dc/gpu.c SIN hardware: se compila contra un KOS simulado (tests/kos_stub) que registra los quads que gpu.c envia
 * a la PVR; aqui se rasterizan (desde los vertices, el atlas twiddled subido por gpu_upload y la paleta) y se comparan
 * pixel a pixel con una instancia en modo software. Cubre proyeccion, UV, flips, ventanas, bancos de paleta y franja de respaldo.
 * Uso: test_gpu rom.ws [frames] [rot 0|1|2] */
#include "../core/ws.h"
#include "../dc/gpu.h"
#include "../dc/proj.h"
#include "kos_stub/kos.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TWIDTAB(x) ( (x&1)|((x&2)<<1)|((x&4)<<2)|((x&8)<<3)|((x&16)<<4)|((x&32)<<5)|((x&64)<<6)|((x&128)<<7)|((x&256)<<8)|((x&512)<<9) )
#define TWIDOUT(x, y) ( TWIDTAB((y)) | (TWIDTAB((x)) << 1) )

/* GPU_SCRIPT=1: la secuencia de botones de tests/regress.c (la misma que el banco y WSDC_REPLAY en la Dreamcast) */
static uint16_t regress_script(int f) {
    if (f % 300 >= 290 && f < 2400) return WS_START;
    if (f < 1500) return 0;
    uint16_t k = 0;
    int p = (f / 40) % 8;
    if (p < 5) k |= WS_X2; else if (p == 6) k |= WS_X4;
    if ((f / 25) % 3 == 0) k |= WS_A;
    if ((f / 33) % 4 == 1) k |= WS_B;
    if ((f / 200) % 5 == 4) k |= WS_X1;
    return k;
}

static uint16_t keys_for(int f) {
    if (getenv("GPU_SCRIPT")) return regress_script(f);
    uint16_t k = 0;
    if ((f % 200) >= 100 && (f % 200) < 106) k |= WS_START;
    if ((f % 150) >= 70 && (f % 150) < 74) k |= WS_A;
    if ((f % 90) >= 40 && (f % 90) < 60) k |= WS_X2;
    return k;
}

static int tex4(const uint8_t *atlas, int x, int y) {
    const uint16_t *a = (const uint16_t *)atlas;
    uint16_t v = a[TWIDOUT(x >> 1, y >> 1)];
    return (v >> (((x & 1) ? 8 : 0) + ((y & 1) ? 4 : 0))) & 15;
}
static uint16_t c565(uint16_t e) {
    int r = (e >> 8) & 15, g = (e >> 4) & 15, b = e & 15;
    return (uint16_t)(((r * 31 / 15) << 11) | ((g * 63 / 15) << 5) | (b * 31 / 15));
}

/* pantalla -> coordenadas WonderSwan (inversa de ws_project) */
static void unproject(int rot, float sx, float sy, float *x, float *y) {
    if (rot == GPU_ROT_NONE) { float s = 640.0f / 224, oy = (480.0f - 144 * s) * 0.5f; *x = sx / s; *y = (sy - oy) / s; return; }
    float s = 480.0f / 224, x0 = (640.0f - 144 * s) * 0.5f;
    if (rot == GPU_ROT_CW) { *x = sy / s; *y = 144 - (sx - x0) / s; } else { *y = (sx - x0) / s; *x = 224 - sy / s; }
}

/* Rasteriza un quad (3 vertices bastan: afin) en los pixeles WonderSwan cuyo centro cae dentro. */
static void raster_quad(const kstub_quad_t *q, int rot, uint16_t *out, uint8_t *drawn) {
    const pvr_vertex_t *v0 = &q->v[0], *v1 = &q->v[1], *v2 = &q->v[2];
    float ex = v1->x - v0->x, ey = v1->y - v0->y, fx = v2->x - v0->x, fy = v2->y - v0->y;
    float det = ex * fy - ey * fx;
    if (fabsf(det) < 1e-6f) return;
    float minx = 1e9f, maxx = -1e9f, miny = 1e9f, maxy = -1e9f;
    for (int i = 0; i < 4; i++) { float wx, wy; unproject(rot, q->v[i].x, q->v[i].y, &wx, &wy);
        if (wx < minx) minx = wx; if (wx > maxx) maxx = wx; if (wy < miny) miny = wy; if (wy > maxy) maxy = wy; }
    int px0 = (int)floorf(minx) - 1, px1 = (int)ceilf(maxx) + 1, py0 = (int)floorf(miny) - 1, py1 = (int)ceilf(maxy) + 1;
    if (px0 < 0) px0 = 0; if (py0 < 0) py0 = 0; if (px1 > WS_W) px1 = WS_W; if (py1 > WS_H) py1 = WS_H;
    uint32_t fmt = q->hdr.txrfmt, kind = (fmt >> 27) & 7;
    for (int y = py0; y < py1; y++)
        for (int x = px0; x < px1; x++) {
            float sx, sy; ws_project(rot, x + 0.5f, y + 0.5f, &sx, &sy);
            float dx = sx - v0->x, dy = sy - v0->y;
            float s = (dx * fy - dy * fx) / det, t = (ex * dy - ey * dx) / det;     /* v0 + s*(v1-v0) + t*(v2-v0) */
            if (s < 0 || s >= 1 || t < 0 || t >= 1) continue;
            float u = v0->u + s * (v1->u - v0->u) + t * (v2->u - v0->u), v = v0->v + s * (v1->v - v0->v) + t * (v2->v - v0->v);
            int tx = (int)floorf(u * 256.0f), ty = (int)floorf(v * 256.0f);
            uint16_t col;
            if (!q->hdr.textured) { uint32_t a = v0->argb; col = (uint16_t)(((a >> 19 & 31) << 11) | ((a >> 10 & 63) << 5) | (a >> 3 & 31)); }
            else {
                if (tx < 0 || tx > 255 || ty < 0 || ty > 255) { printf("UV fuera de la textura: (%d,%d)\n", tx, ty); exit(1); }
                if (kind == 1) col = ((const uint16_t *)q->hdr.ptr)[ty * 256 + tx];                  /* RGB565 lineal (franja) */
                else {
                    int bank = (fmt >> 21) & 63;
                    uint16_t e = kstub_pal[bank * 16 + tex4(q->hdr.ptr, tx, ty)];
                    if ((e >> 12) < 8) continue;                                                      /* punch-through: alpha < ref */
                    col = c565(e);
                }
            }
            out[y * WS_STRIDE + x] = col; drawn[y * WS_W + x] = 1;
        }
}

/* Caso sintetico que fuerza el atlas B: una IRQ de hblank cambia los datos del tile 1 (usado en todo el BG) en cada linea,
 * asi que cada banda necesita su propia version del tile. */
static ws_t *make_syn(void) {
    static const uint8_t main_code[] = {
        0x31, 0xC0, 0x8E, 0xD8,                                  /* xor ax,ax ; mov ds,ax */
        0xC7, 0x06, 0x9C, 0x00, 0x00, 0x01, 0xC7, 0x06, 0x9E, 0x00, 0x00, 0xF0,   /* vector 0x27 -> F000:0100 */
        0xB0, 0x20, 0xE6, 0xB0, 0xB0, 0x80, 0xE6, 0xB2,          /* base de vectores, hblank */
        0xB0, 0x01, 0xE6, 0xA4, 0x30, 0xC0, 0xE6, 0xA5, 0xB0, 0x03, 0xE6, 0xA2,
        0xFB, 0xF4, 0xEB, 0xFD };
    static const uint8_t handler[] = {
        0x50, 0xA0, 0x10, 0x20, 0x04, 0x35, 0xA2, 0x10, 0x20,    /* push ax ; al=[0x2010] ; add al,0x35 ; [0x2010]=al  (fila 0 del tile 1) */
        0xA2, 0x12, 0x20,                                        /* [0x2012]=al (fila 1) */
        0xB0, 0x80, 0xE6, 0xB6, 0x58, 0xCF };
    static uint8_t rom[0x20000]; memset(rom, 0xFF, sizeof rom);
    uint8_t img[0x200]; memset(img, 0x90, sizeof img); memcpy(img, main_code, sizeof main_code); memcpy(img + 0x100, handler, sizeof handler);
    memcpy(rom + 0x10000, img, sizeof img);
    uint8_t *f = rom + 0x20000 - 16; f[0] = 0xEA; f[1] = f[2] = f[3] = 0; f[4] = 0xF0; f[7] = 0; f[11] = 0; f[12] = 0;
    ws_t *w = ws_create(); ws_load_rom(w, rom, sizeof rom);
    ws_out(w, 0x14, 1); ws_out(w, 0x07, 0x20);
    ws_out(w, 0x20, 0x30); ws_out(w, 0x21, 0x07);                /* paleta 0: c1 y c2 */
    for (int r = 0; r < 8; r++) { ws_poke(w, 0x2000 + 16 + r * 2, 0x5A); ws_poke(w, 0x2000 + 16 + r * 2 + 1, 0x3C); }
    for (int i = 0; i < 1024; i++) { ws_poke(w, i * 2, 1); ws_poke(w, i * 2 + 1, 0); }
    ws_out(w, 0x00, 0x01); ws_out(w, 0x04, 0x0A);
    return w;
}

static int compare_run(ws_t *A, ws_t *B, int frames, int rot, const char *label) {
    static uint16_t img[WS_STRIDE * WS_H]; static uint8_t drawn[WS_W * WS_H];
    long bad_frames = 0, bad_px = 0, bframes = 0, maxq = 0, maxb = 0, pbframes = 0, swframes = 0; int shown = 0;
    for (int fr = 0; fr < frames; fr++) {
        ws_set_input(A, keys_for(fr)); ws_set_input(B, keys_for(fr));
        ws_run_visible(A); ws_run_visible(B);
        gpu_upload(A); gpu_draw(A);
        const ws_scene_t *sc = ws_scene(A);
        if (sc->ndirtyB) bframes++;
        if (sc->has_palB) pbframes++;
        if (sc->sw_from < WS_H) swframes++;
        if (sc->nbands > maxb) maxb = sc->nbands;
        if (kstub_nquads > maxq) maxq = kstub_nquads;
        memset(img, 0, sizeof img); memset(drawn, 0, sizeof drawn);
        for (int pass = 0; pass < 2; pass++)                               /* la PVR dibuja la lista OP y luego la PT */
            for (int i = 0; i < kstub_nquads; i++) if ((kstub_quads[i].list == PVR_LIST_PT_POLY) == pass) raster_quad(&kstub_quads[i], rot, img, drawn);
        int diff = 0;
        for (int y = 0; y < WS_H; y++) for (int x = 0; x < WS_W; x++)
            if (!drawn[y * WS_W + x] || img[y * WS_STRIDE + x] != ws_video(B)[y * WS_STRIDE + x]) {
                if (shown < 8) { printf("frame %d dif en (%d,%d): pvr=%04x sw=%04x dibujado=%d (sw_from=%d)\n", fr, x, y, img[y * WS_STRIDE + x], ws_video(B)[y * WS_STRIDE + x], drawn[y * WS_W + x], sc->sw_from); shown++; }
                diff++;
            }
        if (diff) { bad_frames++; bad_px += diff; }
        if (getenv("GPU_HASH")) {                                          /* hash por frame del software y de la PVR */
            uint32_t hs = 2166136261u, hp = 2166136261u;
            for (int y = 0; y < WS_H; y++) for (int x = 0; x < WS_W; x++) {
                hs = (hs ^ ws_video(B)[y * WS_STRIDE + x]) * 16777619u; hp = (hp ^ img[y * WS_STRIDE + x]) * 16777619u;
            }
            printf("HASH %d sw %08x pvr %08x\n", fr, hs, hp);
        }
        if (diff && getenv("GPU_DIFFLOG")) {                               /* por frame: zona de la diferencia y escena */
            int x0 = WS_W, y0 = WS_H, x1 = -1, y1 = -1;
            for (int y = 0; y < WS_H; y++) for (int x = 0; x < WS_W; x++)
                if (!drawn[y * WS_W + x] || img[y * WS_STRIDE + x] != ws_video(B)[y * WS_STRIDE + x]) {
                    if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y;
                }
            printf("DIF frame %d: %d px en x %d-%d y %d-%d; bandas %d (y0:", fr, diff, x0, x1, y0, y1, sc->nbands);
            for (int b = 0; b < sc->nbands; b++) printf(" %d", sc->band[b].y0);
            printf("), tiles B %d, paleta B %d, respaldo desde %d\n", sc->ndirtyB, sc->has_palB, sc->sw_from);
            if (getenv("GPU_DUMP") && atoi(getenv("GPU_DUMP")) == fr) {
                int pri[2] = {0, 0};
                for (int i = 0; i < sc->nspr; i++) pri[(sc->spr[i].flip & 4) != 0]++;
                printf("sprites: %d detras del FG, %d delante\n", pri[0], pri[1]);
                if (getenv("GPU_PX")) {                                    /* sprites que tocan un pixel "x,y" */
                    int px, py; sscanf(getenv("GPU_PX"), "%d,%d", &px, &py);
                    int base = (ws_port(B, 4) & 0x3F) << 9, first = ws_port(B, 5) & 127, cnt = ws_port(B, 6);
                    printf("pixel (%d,%d): pvr=%04x sw=%04x; tabla %04X desde %d, %d sprites\n", px, py, img[py * WS_STRIDE + px], ws_video(B)[py * WS_STRIDE + px], base, first, cnt);
                    for (int i = 0; i < cnt; i++) {
                        int a = base + ((first + i) & 127) * 4;
                        int attr = ws_peek(B, a) | (ws_peek(B, a + 1) << 8), sy = ws_peek(B, a + 2), sx = ws_peek(B, a + 3);
                        int ry = (py - sy) & 255, rx = (px - sx) & 255;
                        if (ry >= 8 || rx >= 8) continue;
                        if (attr & 0x8000) ry = 7 - ry;
                        if (attr & 0x4000) rx = 7 - rx;
                        int t = attr & 0x1FF, lo = ws_peek(B, 0x2000 + t * 16 + ry * 2), hi = ws_peek(B, 0x2000 + t * 16 + ry * 2 + 1);
                        int c = ((lo >> (7 - rx)) & 1) | (((hi >> (7 - rx)) & 1) << 1);
                        printf("  sprite %d: attr %04X tile %d pal %d color %d prio %d\n", i, attr, t, 8 + ((attr >> 9) & 7), c, (attr >> 13) & 1);
                    }
                    printf("  paletas 8-15:"); for (int p = 0x30; p < 0x40; p++) printf(" %02X", ws_port(B, p)); printf("  tonos:"); for (int p = 0x1C; p < 0x20; p++) printf(" %02X", ws_port(B, p)); printf("\n");
                }
                FILE *o = fopen("/tmp/gpu_dump.ppm", "wb");
                fprintf(o, "P6\n%d %d\n255\n", WS_W, WS_H * 2);
                for (int k = 0; k < 2; k++) for (int y = 0; y < WS_H; y++) for (int x = 0; x < WS_W; x++) {
                    uint16_t p = k ? ws_video(B)[y * WS_STRIDE + x] : img[y * WS_STRIDE + x];
                    uint8_t rgb[3] = { (uint8_t)((p >> 11) << 3), (uint8_t)(((p >> 5) & 63) << 2), (uint8_t)((p & 31) << 3) };
                    fwrite(rgb, 1, 3, o);
                }
                fclose(o);
            }
        }
        if (getenv("GPU_MAGENTA")) {                                       /* el software (referencia) pinta magenta puro? */
            int mg = 0;
            for (int y = 0; y < WS_H; y++) for (int x = 0; x < WS_W; x++) mg += ws_video(B)[y * WS_STRIDE + x] == 0xF81F;
            if (mg) printf("frame %d: %d px magenta en el software (respaldo desde %d, paleta B %d)\n", fr, mg, sc->sw_from, sc->has_palB);
        }
        ws_run_vblank(A); ws_run_vblank(B);
    }
    printf("%s rot %d, %d frames: %ld con diferencias (%ld px), %ld con atlas B, %ld con paleta B, %ld con respaldo, max %ld bandas, max %ld quads/frame, %d errores de API\n",
           label, rot, frames, bad_frames, bad_px, bframes, pbframes, swframes, maxb, maxq, kstub_errors);
    return bad_frames || kstub_errors;
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "uso: %s rom.ws|--syn [frames] [rot]\n", argv[0]); return 2; }
    int frames = argc > 2 ? atoi(argv[2]) : 600, rot = argc > 3 ? atoi(argv[3]) : 0;
    extern int ws_debug_layers;
    if (getenv("GPU_SWLAYERS")) ws_debug_layers = atoi(getenv("GPU_SWLAYERS"));   /* capas del software (depuracion) */
    ws_t *A, *B;
    int syn = !strcmp(argv[1], "--syn");
    if (syn) { A = make_syn(); B = make_syn(); ws_set_scene_band_limit(A, 144); }
    else {
        FILE *f = fopen(argv[1], "rb"); if (!f) { perror("rom"); return 2; }
        fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
        uint8_t *buf = malloc(n); if (fread(buf, 1, n, f) != (size_t)n) return 2; fclose(f);
        A = ws_create(); B = ws_create();
        const char *e = strrchr(argv[1], '.');
        if (e && (!strcmp(e, ".wsc") || !strcmp(e, ".WSC"))) { ws_set_force_color(A, 1); ws_set_force_color(B, 1); }
        ws_load_rom(A, buf, n); ws_load_rom(B, buf, n);
        ws_set_scene_band_limit(A, getenv("GPU_BANDS") ? atoi(getenv("GPU_BANDS")) : 64);   /* como dc/main.c */
    }
    ws_set_scene_mode(A, 1);
    gpu_init(); gpu_set_rotation(rot);
    return compare_run(A, B, frames, rot, syn ? "sintetico" : "ROM");
}
