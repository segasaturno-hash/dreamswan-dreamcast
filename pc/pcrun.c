/* Arnes de PC: carga una ROM, ejecuta N frames y vuelca el ultimo a PPM (sin SDL). */
#include "../core/ws.h"
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "uso: %s rom.ws [frames=120] [salida.ppm]\n", argv[0]); return 1; }
    int frames = argc > 2 ? atoi(argv[2]) : 120;
    const char *out = argc > 3 ? argv[3] : "frame.ppm";
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror("rom"); return 1; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *buf = malloc(n);
    if (fread(buf, 1, n, f) != (size_t)n) { fprintf(stderr, "lectura incompleta\n"); return 1; }
    fclose(f);
    ws_t *w = ws_create();
    if (ws_load_rom(w, buf, n)) { fprintf(stderr, "ROM no valida\n"); return 1; }
    printf("ROM %ld bytes, %s, %s\n", n, ws_is_color(w) ? "color" : "mono",
           ws_is_vertical(w) ? "vertical" : "horizontal");
    for (int i = 0; i < frames; i++) ws_run_frame(w);
    const uint16_t *fb = ws_video(w);
    FILE *o = fopen(out, "wb");
    fprintf(o, "P6\n%d %d\n255\n", WS_W, WS_H);
    for (int y = 0; y < WS_H; y++)
        for (int x = 0; x < WS_W; x++) {
            uint16_t p = fb[y * WS_STRIDE + x];
            fputc(((p >> 11) & 31) * 255 / 31, o);
            fputc(((p >> 5) & 63) * 255 / 63, o);
            fputc((p & 31) * 255 / 31, o);
        }
    fclose(o);
    printf("frame %d -> %s\n", frames, out);
    return 0;
}
