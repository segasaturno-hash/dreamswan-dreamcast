/* Prueba de regresion con una ROM real: ejecuta N frames con una secuencia fija de botones y saca un hash
 * del framebuffer, del audio y de los registros. Sirve para comprobar que una optimizacion no cambia NADA.
 *   gcc -O2 -DWS_PROFILE -o /tmp/regress tests/regress.c core/ws.c && /tmp/regress rom.ws 3000
 * Con -DWS_OPHIST saca ademas el histograma de opcodes. */
#include "../core/ws.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef WS_OPHIST
extern uint64_t ws_ophist[256];
#endif
#ifdef WS_IPHIST
uint32_t ws_iphist[1 << 20];
#endif

static uint32_t fnv(uint32_t h, const void *p, size_t n) {
    const uint8_t *b = p;
    for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 16777619u; }
    return h;
}

/* Botones deterministas: START en varios momentos (pasar titulo/menus) y luego un patron de juego. */
static uint16_t script(int f) {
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

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "uso: regress rom.ws [frames] [scene 0/1]\n"); return 1; }
    int frames = argc > 2 ? atoi(argv[2]) : 3000;
    int scene = argc > 3 ? atoi(argv[3]) : 0;
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror(argv[1]); return 1; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *rom = malloc(n);
    if (fread(rom, 1, n, f) != (size_t)n) return 1;
    fclose(f);
    ws_t *w = ws_create();
    { const char *e = strrchr(argv[1], '.'); if (e && (!strcmp(e, ".wsc") || !strcmp(e, ".WSC"))) ws_set_force_color(w, 1); }
    if (ws_load_rom(w, rom, n)) { fprintf(stderr, "ROM no valida\n"); return 1; }
    ws_set_scene_mode(w, scene);
    if (getenv("BANDS")) ws_set_scene_band_limit(w, atoi(getenv("BANDS")));
    static int16_t ab[8192 * 2];
    uint32_t hv = 2166136261u, ha = 2166136261u;
    struct timespec a, b;
    clock_gettime(CLOCK_MONOTONIC, &a);
    for (int i = 0; i < frames; i++) {
#ifdef WS_OPHIST
        if (getenv("OPHIST_FROM") && i == atoi(getenv("OPHIST_FROM"))) memset(ws_ophist, 0, sizeof ws_ophist);
#endif
        ws_set_input(w, script(i));
        ws_run_frame(w);
        int got = ws_audio_read(w, ab, 8192);
        ha = fnv(ha, ab, (size_t)got * 4);
        if (!scene && getenv("HASHALL")) printf("F %d %08x\n", i, fnv(2166136261u, ws_video(w), WS_STRIDE * WS_H * 2));
        if (!scene) hv = fnv(hv, ws_video(w), WS_STRIDE * WS_H * 2);
        else {
            const ws_scene_t *sc = ws_scene(w); hv = fnv(hv, &sc->nquads, sizeof sc->nquads); hv = fnv(hv, sc->quads, sc->nquads * sizeof sc->quads[0]);
            if (getenv("SCENESTAT")) {
                static long nb, nq, nsw, swl, why[4], nf, mq;
                nb += sc->nbands; nq += sc->nquads; nf++;
                long q = sc->nquads + sc->nspr; if (q > mq) { mq = q; }
                if (i == frames - 1) printf("  max quads+sprites/frame: %ld\n", mq);
                if (sc->sw_from < WS_H) { nsw++; swl += WS_H - sc->sw_from; why[sc->sw_reason & 3]++; }
                if ((i + 1) % 100 == 0) {
                    printf("  %4d-%4d: bandas %.1f quads %.0f respaldo %ld frames (%.0f lineas/f) motivos tiles %ld paleta %ld bandas %ld\n",
                           i - 98, i + 1, (double)nb / nf, (double)nq / nf, nsw, nsw ? (double)swl / nsw : 0.0, why[2], why[3], why[1]);
                    nb = nq = nsw = swl = nf = 0; memset(why, 0, sizeof why);
                }
            }
        }
        if ((i + 1) % 500 == 0) printf("frame %5d  video %08x  audio %08x\n", i + 1, hv, ha);
        if (getenv("SAVESTAT")) {                          /* escrituras en la memoria de partida por tramo */
            static uint32_t last; static int lastf;
            uint32_t c = ws_save_counter(w);
            if (c != last) { printf("  frame %4d: %u escrituras de partida (desde frame %d)\n", i, c - last, lastf); last = c; lastf = i; }
        }
#ifdef WS_PROFILE
        if (getenv("PERFRAME") && (i + 1) % 100 == 0) {
            static uint64_t last; uint64_t c = ws_icount(w);
            printf("  frames %4d-%4d: %6.0f instr/frame\n", i - 98, i + 1, (c - last) / 100.0); last = c;
        }
#endif
    }
    clock_gettime(CLOCK_MONOTONIC, &b);
    uint16_t r[8]; for (int i = 0; i < 8; i++) r[i] = ws_reg(w, i);
    printf("FINAL video %08x audio %08x regs %08x\n", hv, ha, fnv(2166136261u, r, sizeof r));
    double s = (b.tv_sec - a.tv_sec) + (b.tv_nsec - a.tv_nsec) / 1e9;
    printf("%.3f s, %.0f fps", s, frames / s);
#ifdef WS_PROFILE
    printf(", %.0f instr/frame", (double)ws_icount(w) / frames);
#endif
    printf("\n");
#ifdef WS_IPHIST
    /* direcciones mas ejecutadas con sus bytes (ojo: el opcode se cuenta en su direccion tras los prefijos) */
    for (int k = 0; k < 12; k++) {
        uint32_t best = 0;
        for (uint32_t a = 1; a < (1u << 20); a++) if (ws_iphist[a] > ws_iphist[best]) best = a;
        printf("  %05X x%u :", best, ws_iphist[best]);
        for (int b = 0; b < 6; b++) printf(" %02X", ws_peek(w, best + b));
        printf("\n");
        ws_iphist[best] = 0;
    }
#endif
#ifdef WS_OPHIST
    uint64_t tot = 0; for (int i = 0; i < 256; i++) tot += ws_ophist[i];
    for (int k = 0; k < 30; k++) {
        int best = 0; for (int i = 1; i < 256; i++) if (ws_ophist[i] > ws_ophist[best]) best = i;
        printf("  %02X %5.2f%%\n", best, 100.0 * ws_ophist[best] / tot);
        ws_ophist[best] = 0;
    }
#endif
    return 0;
}
