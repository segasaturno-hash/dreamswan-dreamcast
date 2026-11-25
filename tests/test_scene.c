/* Test de oro del render por escena.
 * Dos instancias con la misma ROM y las mismas entradas: A en modo escena, B en modo software.
 * Un rasterizador de referencia (independiente del nucleo) dibuja la escena de A leyendo SOLO el atlas 4bpp
 * twiddled (formato PVR/KOS) y la paleta ARGB4444, y se compara pixel a pixel con el frame de B.
 * Uso: test_scene rom.ws [frames] */
#include "scene_ref.h"

static uint16_t keys_for(int f) {
    uint16_t k = 0;
    if ((f % 200) >= 100 && (f % 200) < 106) k |= WS_START;
    if ((f % 150) >= 70 && (f % 150) < 74) k |= WS_A;
    if ((f % 90) >= 40 && (f % 90) < 60) k |= WS_X2;
    return k;
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "uso: %s rom.ws [frames]\n", argv[0]); return 2; }
    int frames = argc > 2 ? atoi(argv[2]) : 1500;
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror("rom"); return 2; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *buf = malloc(n);
    if (fread(buf, 1, n, f) != (size_t)n) return 2;
    fclose(f);
    ws_t *A = ws_create(), *B = ws_create();
    ws_load_rom(A, buf, n); ws_load_rom(B, buf, n);
    ws_set_scene_mode(A, 1);
    if (argc > 3) ws_set_scene_band_limit(A, atoi(argv[3]));
    static uint16_t comp[WS_STRIDE * WS_H];
    long b_frames = 0, b_tiles = 0, why[4] = {0}, from_hist[4] = {0}, bad_frames = 0, bad_px = 0, fb_frames = 0, bands = 0, quads = 0, sprs = 0, up_tiles = 0, up_all = 0, multi = 0;
    int shown = 0;
    for (int fr = 0; fr < frames; fr++) {
        ws_set_input(A, keys_for(fr)); ws_set_input(B, keys_for(fr));
        ws_run_visible(A); ws_run_visible(B);
        const ws_scene_t *sc = ws_scene(A);
        sync_atlas(A, sc);
        memset(comp, 0, sizeof comp);
        raster_scene(sc, comp);
        for (int y = sc->sw_from; y < WS_H; y++) memcpy(comp + y * WS_STRIDE, ws_video(A) + y * WS_STRIDE, WS_STRIDE * 2);
        int diff = 0;
        for (int y = 0; y < WS_H; y++)
            for (int x = 0; x < WS_W; x++)
                if (comp[y * WS_STRIDE + x] != ws_video(B)[y * WS_STRIDE + x]) {
                    if (shown < 8) { printf("frame %d dif en (%d,%d): escena=%04x sw=%04x (bandas=%d sw_from=%d)\n", fr, x, y, comp[y * WS_STRIDE + x], ws_video(B)[y * WS_STRIDE + x], sc->nbands, sc->sw_from); shown++; }
                    diff++;
                }
        if (diff) { bad_frames++; bad_px += diff; }
        if (sc->sw_from < WS_H) { fb_frames++; why[sc->sw_reason]++; from_hist[sc->sw_from < 20 ? 0 : sc->sw_from < 72 ? 1 : sc->sw_from < 120 ? 2 : 3]++; }
        if (sc->ndirtyB) { b_frames++; b_tiles += sc->ndirtyB; }
        if (sc->nbands > 1) multi++;
        bands += sc->nbands; quads += sc->nquads; sprs += sc->nspr;
        if (sc->all_dirty) up_all++; else up_tiles += sc->ndirty;
        /* verificacion del atlas contra la carga de referencia de KOS (cada 50 frames) */
        if (fr % 50 == 0) {
            static uint8_t lin[256 * 256 / 2], ref[32768];
            for (int t = 0; t < 1024; t++) {
                const uint8_t *px = ws_tile_indices(A, t);
                int ax = (t & 31) * 8, ay = (t >> 5) * 8;
                for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) {
                    int X = ax + x, Y = ay + y, o = (X + Y * 256) >> 1;
                    if (X & 1) lin[o] = (lin[o] & 0x0F) | (px[y * 8 + x] << 4); else lin[o] = (lin[o] & 0xF0) | px[y * 8 + x];
                }
            }
            kos_load_4bpp(lin, ref, 256, 256);
            if (memcmp(ref, atlas[0], sizeof ref)) { printf("frame %d: el atlas NO coincide con la carga de referencia de KOS\n", fr); bad_frames++; }
        }
        ws_run_vblank(A); ws_run_vblank(B);
    }
    printf("%d frames: %ld con diferencias (%ld px), %ld con respaldo software, %ld con >1 banda\n", frames, bad_frames, bad_px, fb_frames, multi);
    printf("media por frame: %.2f bandas, %.0f quads de tiles, %.1f sprites; subidas: %ld completas, %.1f tiles/frame\n",
           (double)bands / frames, (double)quads / frames, (double)sprs / frames, up_all, (double)up_tiles / frames);
    printf("frames con atlas B: %ld (%.1f tiles B/frame en ellos)\n", b_frames, b_frames ? (double)b_tiles / b_frames : 0.0);
    printf("respaldo por: %ld bandas/quads, %ld tiles, %ld paleta; inicio en linea <20: %ld, <72: %ld, <120: %ld, resto: %ld\n", why[1], why[2], why[3], from_hist[0], from_hist[1], from_hist[2], from_hist[3]);
    return bad_frames != 0;
}
