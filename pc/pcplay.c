/* pcplay: ejecuta una ROM con entradas simuladas y vuelca frames a PPM.
 * uso: pcplay rom.ws prefijo total cada [frame,mascara,duracion ...]
 * mascara en decimal: START=256 A=512 B=1024 X1=1 X2=2 X3=4 X4=8 */
#include "../core/ws.h"
#include <stdio.h>
#include <stdlib.h>

static void dump(const ws_t *w, const char *path) {
    FILE *o = fopen(path, "wb");
    fprintf(o, "P6\n%d %d\n255\n", WS_W, WS_H);
    const uint16_t *fb = ws_video(w);
    for (int y = 0; y < WS_H; y++)
        for (int x = 0; x < WS_W; x++) {
            uint16_t p = fb[y * WS_STRIDE + x];
            fputc(((p >> 11) & 31) * 255 / 31, o); fputc(((p >> 5) & 63) * 255 / 63, o); fputc((p & 31) * 255 / 31, o);
        }
    fclose(o);
}

int main(int argc, char **argv) {
    if (argc < 5) { fprintf(stderr, "uso: %s rom prefijo total cada [frame,mask,dur ...]\n", argv[0]); return 1; }
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror("rom"); return 1; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *buf = malloc(n);
    if (fread(buf, 1, n, f) != (size_t)n) return 1;
    fclose(f);
    int total = atoi(argv[3]), every = atoi(argv[4]);
    int ev[64][3], nev = 0;
    for (int i = 5; i < argc && nev < 64; i++)
        if (sscanf(argv[i], "%d,%d,%d", &ev[nev][0], &ev[nev][1], &ev[nev][2]) == 3) nev++;
    ws_t *w = ws_create();
    if (ws_load_rom(w, buf, n)) { fprintf(stderr, "ROM no valida\n"); return 1; }
    for (int fr = 0; fr <= total; fr++) {
        uint16_t keys = 0;
        for (int e = 0; e < nev; e++) if (fr >= ev[e][0] && fr < ev[e][0] + ev[e][2]) keys |= ev[e][1];
        ws_set_input(w, keys);
        ws_run_frame(w);
        int16_t tmp[4096]; while (ws_audio_read(w, tmp, 2048) > 0) {}
        if (fr % every == 0) { char p[512]; snprintf(p, sizeof p, "%s_%05d.ppm", argv[2], fr); dump(w, p); }
    }
    return 0;
}
