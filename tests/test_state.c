/* Estados guardados: cargar un estado y seguir tiene que dar EXACTAMENTE lo mismo que no haberse ido.
 * Para cada punto de guardado: maquina A juega hasta N, guarda, sigue M frames (hash de video, audio y registros);
 * maquina B (nueva, misma ROM) carga el estado y juega los mismos M frames con los mismos botones. Deben coincidir.
 * Ademas: rechazar estados de otra ROM, de otra version y danados.
 *   gcc -O2 -o /tmp/test_state tests/test_state.c core/ws.c && /tmp/test_state rom.ws [rom2.wsc ...] */
#include "../core/ws.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FALLO: " __VA_ARGS__); printf("\n"); fails++; } } while (0)

static uint16_t script(int f) {     /* los botones de tests/regress.c */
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

static uint32_t fnv(uint32_t h, const void *p, size_t n) {
    const uint8_t *b = p;
    for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 16777619u; }
    return h;
}

static uint8_t *rom_data; static long rom_len;

static ws_t *fresh(int scene) {
    ws_t *w = ws_create();
    ws_load_rom(w, rom_data, rom_len);
    ws_set_scene_mode(w, scene);
    return w;
}

/* juega los frames [from, to) y devuelve un hash de todo lo observable */
static uint32_t play(ws_t *w, int from, int to, int scene) {
    static int16_t ab[8192 * 2];
    uint32_t h = 2166136261u;
    for (int i = from; i < to; i++) {
        ws_set_input(w, script(i));
        ws_run_frame(w);
        int got = ws_audio_read(w, ab, 8192);
        h = fnv(h, ab, (size_t)got * 4);
        if (!scene) h = fnv(h, ws_video(w), WS_STRIDE * WS_H * 2);
        else { const ws_scene_t *sc = ws_scene(w); h = fnv(h, &sc->nquads, sizeof sc->nquads); h = fnv(h, sc->quads, sc->nquads * sizeof sc->quads[0]);
               h = fnv(h, &sc->nspr, sizeof sc->nspr); h = fnv(h, sc->spr, sc->nspr * sizeof sc->spr[0]); }
    }
    for (int r = 0; r < 8; r++) { uint16_t v = ws_reg(w, r); h = fnv(h, &v, 2); }
    size_t n; uint8_t *sv = ws_save_data(w, &n); if (n) h = fnv(h, sv, n);
    return h;
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "uso: test_state rom...\n"); return 2; }
    for (int a = 1; a < argc; a++) {
        FILE *f = fopen(argv[a], "rb");
        if (!f) { perror(argv[a]); return 2; }
        fseek(f, 0, SEEK_END); rom_len = ftell(f); fseek(f, 0, SEEK_SET);
        rom_data = malloc(rom_len);
        if (fread(rom_data, 1, rom_len, f) != (size_t)rom_len) return 2;
        fclose(f);
        const int points[] = { 1, 300, 1200, 1700, 2200, 2700 }, M = 600;
        for (int scene = 0; scene < 2; scene++)
            for (unsigned k = 0; k < sizeof points / sizeof points[0]; k++) {
                int N = points[k];
                ws_t *A = fresh(scene);
                play(A, 0, N, scene);
                size_t sz = ws_state_save(A, NULL, 0);
                uint8_t *st = malloc(sz);
                size_t got = ws_state_save(A, st, sz);
                CHECK(got == sz, "%s: tamano del estado %zu != %zu", argv[a], got, sz);
                uint32_t ha = play(A, N, N + M, scene);
                ws_t *B = fresh(scene);
                play(B, 0, 37, scene);                      /* B en otro sitio: el estado tiene que mandar */
                int r = ws_state_load(B, st, sz);
                CHECK(r == 0, "%s: carga fallida (%d)", argv[a], r);
                uint32_t hb = play(B, N, N + M, scene);
                CHECK(ha == hb, "%s modo %s, estado en el frame %d: %08x != %08x", argv[a], scene ? "escena" : "software", N, ha, hb);
                if (scene == 0 && k == 2) {
                    printf("  %s: estado de %zu bytes sin comprimir\n", argv[a], sz);
                    if (getenv("DUMPSTATE")) { char nm[300]; snprintf(nm, sizeof nm, "%s.%d.state", getenv("DUMPSTATE"), a);
                        FILE *o = fopen(nm, "wb"); fwrite(st, 1, sz, o); fclose(o); }
                    st[5] ^= 1;                              /* version */
                    CHECK(ws_state_load(B, st, sz) == -2, "otra version deberia rechazarse");
                    st[5] ^= 1;
                    CHECK(ws_state_load(B, st, sz - 10) == -4, "estado corto deberia rechazarse");
                }
                free(st); ws_destroy(A); ws_destroy(B);
            }
        free(rom_data);
    }
    /* estado de otra ROM */
    if (argc > 2) {
        FILE *f1 = fopen(argv[1], "rb"), *f2 = fopen(argv[2], "rb");
        long n1, n2; fseek(f1, 0, SEEK_END); n1 = ftell(f1); fseek(f1, 0, SEEK_SET); fseek(f2, 0, SEEK_END); n2 = ftell(f2); fseek(f2, 0, SEEK_SET);
        uint8_t *r1 = malloc(n1), *r2 = malloc(n2);
        if (fread(r1, 1, n1, f1) != (size_t)n1 || fread(r2, 1, n2, f2) != (size_t)n2) return 2;
        fclose(f1); fclose(f2);
        ws_t *A = ws_create(), *B = ws_create(); ws_load_rom(A, r1, n1); ws_load_rom(B, r2, n2);
        size_t sz = ws_state_save(A, NULL, 0); uint8_t *st = malloc(sz); ws_state_save(A, st, sz);
        CHECK(ws_state_load(B, st, sz) == -3, "estado de otra ROM deberia rechazarse");
    }
    printf(fails ? "%d FALLOS\n" : "OK: estados guardados exactos\n", fails);
    return fails != 0;
}
