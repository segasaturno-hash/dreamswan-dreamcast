/* ROM paginada (ws_load_rom_paged) contra ROM entera: mismas entradas, mismo resultado frame a frame (video del modo
 * software, audio, registros). La cache es pequena a proposito para que haya expulsiones.
 *   gcc -O2 -o /tmp/test_paged tests/test_paged.c core/ws.c && /tmp/test_paged rom [frames] [huecos] */
#include "../core/ws.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { FILE *f; long size; uint32_t pad; long reads; } src_t;

/* Banco de la imagen rellenada: el relleno (si la ROM no es potencia de 2) va al principio y es 0xFF. */
static int reader(void *ctx, uint32_t bank, uint8_t *dst) {
    src_t *s = ctx;
    long off = (long)bank * 65536 - (long)s->pad;
    memset(dst, 0xFF, 65536);
    long from = off < 0 ? -off : 0, n = 65536 - from;
    if (n <= 0) return 0;
    if (fseek(s->f, off + from, SEEK_SET) || fread(dst + from, 1, (size_t)n, s->f) != (size_t)n) return -1;
    s->reads++;
    return 0;
}

static uint16_t script(int f) {        /* el de la sonda de bancos de Beat Mania: titulo, menus con X3, luego teclas */
    if (f < 800) return 0;
    if (f < 806) return WS_START;
    if (f < 3600) return (f % 150) < 6 ? WS_X3 : 0;
    static const uint16_t k[] = { WS_A, WS_B, WS_X1, WS_X2, WS_X4, WS_Y1, WS_Y2, WS_Y3, WS_Y4 };
    return (f % 9) < 3 ? k[(f / 9) % 9] : 0;
}

static uint32_t fnv(uint32_t h, const void *p, size_t n) {
    const uint8_t *b = p;
    for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 16777619u; }
    return h;
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "uso: %s rom [frames] [huecos]\n", argv[0]); return 2; }
    int frames = argc > 2 ? atoi(argv[2]) : 3000, slots = argc > 3 ? atoi(argv[3]) : 16;
    src_t s = { fopen(argv[1], "rb"), 0, 0, 0 };
    if (!s.f) { perror("rom"); return 2; }
    fseek(s.f, 0, SEEK_END); s.size = ftell(s.f); fseek(s.f, 0, SEEK_SET);
    uint8_t *rom = malloc(s.size);
    if (fread(rom, 1, s.size, s.f) != (size_t)s.size) return 2;
    s.pad = (uint32_t)(ws_rom_alloc_size(s.size) - s.size);
    const char *e = strrchr(argv[1], '.');
    int color = e && (!strcmp(e, ".wsc") || !strcmp(e, ".WSC"));
    ws_t *A = ws_create(), *B = ws_create();
    if (color) { ws_set_force_color(A, 1); ws_set_force_color(B, 1); }
    if (ws_load_rom(A, rom, s.size) || ws_load_rom_paged(B, s.size, slots, reader, &s)) { printf("FALLO al cargar\n"); return 1; }
    static int16_t aa[8192 * 2], ab[8192 * 2];
    int bad = 0;
    for (int i = 0; i < frames && !bad; i++) {
        ws_set_input(A, script(i)); ws_set_input(B, script(i));
        ws_run_frame(A); ws_run_frame(B);
        int na = ws_audio_read(A, aa, 8192), nb = ws_audio_read(B, ab, 8192);
        uint32_t ha = fnv(2166136261u, ws_video(A), WS_STRIDE * WS_H * 2), hb = fnv(2166136261u, ws_video(B), WS_STRIDE * WS_H * 2);
        if (na != nb || memcmp(aa, ab, (size_t)na * 4) || ha != hb) { printf("frame %d: DISTINTO (video %08x/%08x audio %d/%d)\n", i, ha, hb, na, nb); bad = 1; }
        for (int r = 0; r < 8 && !bad; r++) if (ws_reg(A, r) != ws_reg(B, r)) { printf("frame %d: registro %d distinto\n", i, r); bad = 1; }
    }
    /* estados guardados entre una y otra: el de la entera se carga en la paginada */
    size_t sz = ws_state_save(A, NULL, 0);
    uint8_t *st = malloc(sz);
    ws_state_save(A, st, sz);
    int r = ws_state_load(B, st, sz);
    printf("%s: %d frames, %d huecos de 64 KB: %s; lecturas %ld (fallos %u); estado de la entera en la paginada: %d\n",
           argv[1], frames, slots, bad ? "FALLO" : "IGUAL", s.reads, ws_rom_misses(B), r);
    return bad || r;
}
