/* Barrido de compatibilidad: una ROM, N frames con botones automaticos (pulsa START/A al principio para pasar
 * titulos y luego machaca cruceta y botones), y saca:
 *   - datos de cabecera (color, vertical, tipo de guardado),
 *   - imagenes distintas por tramo de 600 frames (si se queda en 1, esta congelado),
 *   - muestras de audio no silenciosas,
 *   - 8 capturas en un fichero RGB crudo (tools/sweep_sheet.py hace la hoja de contactos).
 * Los opcodes no implementados los imprime el nucleo por stderr.
 *   gcc -O2 -o /tmp/sweep tests/sweep.c core/ws.c && /tmp/sweep rom.ws 3600 salida.rgb */
#include "../core/ws.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint16_t script(int f, int vert) {
    uint16_t k = 0;
    if (getenv("SWEEP_ALLKEYS") && f >= 300) {         /* cada boton por turno: 6 frames cada 60 */
        static const uint16_t all[] = { WS_START, WS_A, WS_B, WS_X1, WS_X2, WS_X3, WS_X4, WS_Y1, WS_Y2, WS_Y3, WS_Y4 };
        return (f % 60) < 6 ? all[(f / 60) % 11] : 0;
    }
    if (f < 1200) {                                   /* titulos y menus: START y A alternos */
        int p = f % 120;
        if (p >= 60 && p < 66) k |= (f / 120) % 2 ? WS_A : WS_START;
        return k;
    }
    if (f % 600 >= 590) return WS_START;              /* de vez en cuando START (pausa / seguir) */
    int d = (f / 40) % 8;
    uint16_t right = vert ? WS_Y2 : WS_X2, left = vert ? WS_Y4 : WS_X4, up = vert ? WS_Y1 : WS_X1, down = vert ? WS_Y3 : WS_X3;
    if (d < 4) k |= right; else if (d == 5) k |= left; else if (d == 6) k |= up; else if (d == 7) k |= down;
    if ((f / 12) % 3 == 0) k |= WS_A;
    if ((f / 33) % 4 == 1) k |= WS_B;
    return k;
}

static uint32_t fnv(const uint16_t *v) {
    uint32_t h = 2166136261u;
    for (int y = 0; y < WS_H; y++) for (int x = 0; x < WS_W; x++) { h ^= v[y * WS_STRIDE + x]; h *= 16777619u; }
    return h;
}

int main(int argc, char **argv) {
    if (argc < 4) { fprintf(stderr, "uso: %s rom frames salida.rgb\n", argv[0]); return 2; }
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror("rom"); return 2; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *rom = malloc(n);
    if (fread(rom, 1, n, f) != (size_t)n) return 2;
    fclose(f);
    const uint8_t *h = rom + n - 10;
    ws_t *w = ws_create();
    { const char *e = strrchr(argv[1], '.'); if (e && (!strcmp(e, ".wsc") || !strcmp(e, ".WSC"))) ws_set_force_color(w, 1); }
    if (ws_load_rom(w, rom, n) < 0) { printf("RESULT carga=FALLA\n"); return 1; }
    ws_audio_set_rate(w, 24000);
    int frames = atoi(argv[2]), vert = ws_is_vertical(w);
    printf("HDR color=%d vertical=%d romsize=%02X save=%02X sram=%lu\n", ws_is_color(w), vert, h[4], h[5], (unsigned long)ws_sram_size(w));
    FILE *o = fopen(argv[3], "wb");
    int step = frames / 8;
    static uint32_t seen[600];
    int distinct_total = 0, frozen_windows = 0;
    long loud = 0, samples = 0;
    static int16_t ab[4096 * 2];
    char line[256] = "";
    for (int i = 0; i < frames; i++) {
        ws_set_input(w, script(i, vert));
        ws_run_frame(w);
        int got;
        while ((got = ws_audio_read(w, ab, 4096)) > 0) {
            for (int k = 0; k < got * 2; k++) if (ab[k] > 300 || ab[k] < -300) loud++;
            samples += got;
        }
        uint32_t hv = fnv(ws_video(w));
        int wi = i % 600, dup = 0;
        for (int k = 0; k < wi; k++) if (seen[k] == hv) { dup = 1; break; }
        seen[wi] = hv;
        static int distinct;
        if (wi == 0) distinct = 0;
        if (!dup) distinct++;
        if (wi == 599) {
            char b[16]; snprintf(b, sizeof b, " %d", distinct); strcat(line, b);
            distinct_total += distinct;
            if (distinct <= 1) frozen_windows++;
        }
        if ((i + 1) % step == 0) {
            const uint16_t *v = ws_video(w);
            for (int y = 0; y < WS_H; y++) for (int x = 0; x < WS_W; x++) {
                uint16_t p = v[y * WS_STRIDE + x];
                uint8_t rgb[3] = { (uint8_t)((p >> 11) << 3), (uint8_t)(((p >> 5) & 63) << 2), (uint8_t)((p & 31) << 3) };
                fwrite(rgb, 1, 3, o);
            }
        }
    }
    fclose(o);
    printf("IMG distintas por tramo de 600:%s  (tramos congelados: %d)\n", line, frozen_windows);
    printf("AUDIO %.1f%% de muestras con sonido\n", samples ? 100.0 * loud / (samples * 2) : 0.0);
    printf("SAVE escrituras=%u\n", ws_save_counter(w));
    { uint8_t op; uint16_t cs, ip; uint32_t nb = ws_bad_opcodes(w, &op, &cs, &ip);
      if (nb) printf("BADOP %u opcodes sin implementar; el primero %02X en %04X:%04X\n", nb, op, cs, ip);
      else printf("BADOP 0\n"); }
    return 0;
}
