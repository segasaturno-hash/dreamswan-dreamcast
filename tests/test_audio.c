/* Prueba de audio: onda cuadrada de 440 Hz en el canal 1, paneo y silencio. */
#include "../core/ws.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FALLO: " __VA_ARGS__); printf("\n"); fails++; } } while (0)

static int collect(ws_t *w, int frames, int16_t *buf, int cap) {
    int n = 0;
    for (int i = 0; i < frames; i++) {
        ws_run_frame(w);
        n += ws_audio_read(w, buf + n * 2, cap - n);
    }
    return n;
}

int main(void) {
    static uint8_t rom[0x20000];
    memset(rom, 0xFF, sizeof rom);
    rom[0x10000] = 0xEB; rom[0x10001] = 0xFE;                     /* jmp $ */
    uint8_t *foot = rom + 0x20000 - 16;
    foot[0] = 0xEA; foot[4] = 0xF0; foot[1] = foot[2] = foot[3] = 0; foot[7] = 0; foot[12] = 0;
    ws_t *w = ws_create();
    ws_load_rom(w, rom, sizeof rom);
    static int16_t buf[2 * 60000];

    /* wavetable en 0x0200: ch1 = 8 bytes 0xFF + 8 bytes 0x00 (cuadrada) */
    ws_out(w, 0x8F, 0x08);
    for (int i = 0; i < 8; i++) ws_poke(w, 0x200 + i, 0xFF);
    ws_out(w, 0x80, 1830 & 0xFF); ws_out(w, 0x81, 1830 >> 8);      /* periodo 218 ciclos -> ~440.5 Hz */
    ws_out(w, 0x88, 0xFF);
    ws_out(w, 0x90, 0x01);

    int n = collect(w, 76, buf, 60000);                             /* ~1 s */
    CHECK(n > 40000 && n < 46000, "tramas de audio en ~1 s: %d", n);
    int cross = 0, state = 0, peak = 0;
    for (int i = 4000; i < n; i++) {
        int v = buf[i * 2];
        if (abs(v) > peak) peak = abs(v);
        if (v > 800 && state <= 0) { if (state < 0) cross++; state = 1; }
        else if (v < -800 && state >= 0) { if (state > 0) cross++; state = -1; }
    }
    double secs = (n - 4000) / 44100.0;
    double hz = cross / 2.0 / secs;
    printf("frecuencia medida: %.1f Hz (pico %d)\n", hz, peak);
    CHECK(hz > 436 && hz < 445, "pitch 440 Hz, medido %.1f", hz);
    CHECK(peak > 3000, "amplitud suficiente (%d)", peak);

    /* paneo: volumen solo izquierdo */
    ws_out(w, 0x88, 0xF0);
    collect(w, 4, buf, 60000);
    n = collect(w, 8, buf, 60000);
    int pl = 0, pr = 0;
    for (int i = 0; i < n; i++) { if (abs(buf[i * 2]) > pl) pl = abs(buf[i * 2]); if (abs(buf[i * 2 + 1]) > pr) pr = abs(buf[i * 2 + 1]); }
    CHECK(pl > 3000 && pr < 200, "paneo izquierdo (L=%d R=%d)", pl, pr);

    /* silencio */
    ws_out(w, 0x90, 0x00);
    collect(w, 40, buf, 60000);
    n = collect(w, 4, buf, 60000);
    int pk = 0;
    for (int i = 0; i < n; i++) if (abs(buf[i * 2]) > pk) pk = abs(buf[i * 2]);
    CHECK(pk < 100, "silencio tras desactivar el canal (pico %d)", pk);

    printf(fails ? "%d FALLOS\n" : "OK: audio\n", fails);
    ws_destroy(w);
    return fails != 0;
}
