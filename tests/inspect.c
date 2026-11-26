/* Depuracion: ejecuta una ROM con los botones de regress.c hasta el frame N y vuelca el estado de video y un PPM.
 *   gcc -O2 -o /tmp/inspect tests/inspect.c core/ws.c && /tmp/inspect rom.ws N salida.ppm */
#include "../core/ws.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
    if (argc < 4) return 1;
    FILE *f = fopen(argv[1], "rb");
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *rom = malloc(n); if (fread(rom, 1, n, f) != (size_t)n) return 1; fclose(f);
    ws_t *w = ws_create();
    { const char *e = strrchr(argv[1], '.'); if (e && (!strcmp(e, ".wsc") || !strcmp(e, ".WSC"))) ws_set_force_color(w, 1); }
    ws_load_rom(w, rom, n);
    int frames = atoi(argv[2]);
    extern int ws_debug_layers;
    for (int i = 0; i < frames; i++) {
        if (i == frames - 1 && getenv("LAYERS")) ws_debug_layers = atoi(getenv("LAYERS"));   /* solo en el ultimo frame */
        if (i == frames - 1 && getenv("FORCEPAL") && !ws_is_color(w))      /* mono: paletas visibles para ver que hay */
            for (int p = 0x20; p < 0x40; p += 2) { ws_out(w, p, 0x40); ws_out(w, p + 1, 0x72); }
        ws_set_input(w, script(i)); ws_run_frame(w);
    }
    printf("disp(00)=%02X bg(01)=%02X modo(60)=%02X lcd(14)=%02X mapas(07)=%02X\n", ws_port(w, 0), ws_port(w, 1), ws_port(w, 0x60), ws_port(w, 0x14), ws_port(w, 7));
    printf("ventana FG(08-0B)=%02X %02X %02X %02X  sprites(0C-0F)=%02X %02X %02X %02X\n", ws_port(w, 8), ws_port(w, 9), ws_port(w, 10), ws_port(w, 11),
           ws_port(w, 12), ws_port(w, 13), ws_port(w, 14), ws_port(w, 15));
    int bg = ws_port(w, 1);
    uint16_t c = ws_peek(w, 0xFE00 + bg * 2) | (ws_peek(w, 0xFE00 + bg * 2 + 1) << 8);
    printf("color de fondo = paleta %d color %d = 0x%03X\n", bg >> 4, bg & 15, c & 0xFFF);
    if (!ws_is_color(w)) { printf("mono: tonos(1C-1F)"); for (int p = 0x1C; p < 0x40; p++) printf("%s%02X", p == 0x20 ? "  paletas(20-3F) " : " ", ws_port(w, p)); printf("\n"); }
    printf("paleta 0: "); for (int i = 0; i < 16; i++) printf("%03X ", (ws_peek(w, 0xFE00 + i * 2) | (ws_peek(w, 0xFE01 + i * 2) << 8)) & 0xFFF); printf("\n");
    FILE *o = fopen(argv[3], "wb");
    fprintf(o, "P6\n%d %d\n255\n", WS_W, WS_H);
    const uint16_t *v = ws_video(w);
    for (int y = 0; y < WS_H; y++) for (int x = 0; x < WS_W; x++) {
        uint16_t p = v[y * WS_STRIDE + x];
        uint8_t rgb[3] = { (uint8_t)((p >> 11) << 3), (uint8_t)(((p >> 5) & 63) << 2), (uint8_t)((p & 31) << 3) };
        fwrite(rgb, 1, 3, o);
    }
    fclose(o);
    return 0;
}
