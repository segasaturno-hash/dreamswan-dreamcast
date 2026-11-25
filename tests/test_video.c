/* Video en modo color: 4bpp packed y planar, hflip, FG transparente, sprite con paleta propia. */
#include "../core/ws.h"
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FALLO: " __VA_ARGS__); printf("\n"); fails++; } } while (0)

static uint16_t c565(int r, int g, int b) { return (uint16_t)(((r * 31 / 15) << 11) | ((g * 63 / 15) << 5) | (b * 31 / 15)); }
static void setpal(ws_t *w, int pal, int c, int rgb12) {
    uint32_t a = 0xFE00 + pal * 32 + c * 2;
    ws_poke(w, a, rgb12 & 0xFF); ws_poke(w, a + 1, rgb12 >> 8);
}

int main(void) {
    static uint8_t rom[0x20000];
    memset(rom, 0xFF, sizeof rom);
    rom[0x10000] = 0xEB; rom[0x10001] = 0xFE;
    uint8_t *foot = rom + 0x20000 - 16;
    foot[0] = 0xEA; foot[4] = 0xF0; foot[1] = foot[2] = foot[3] = 0; foot[7] = 1; foot[12] = 0;  /* color */
    ws_t *w = ws_create();
    ws_load_rom(w, rom, sizeof rom);
    CHECK(ws_is_color(w), "detecta color");

    for (int c = 0; c < 16; c++) setpal(w, 0, c, c * 0x111);       /* gris i/15 */
    setpal(w, 9, 1, 0x0F00);                                       /* paleta 9 color 1 = rojo */
    ws_out(w, 0x14, 1);
    ws_out(w, 0x60, 0xE0);                                         /* color 4bpp packed */
    ws_out(w, 0x00, 1);
    ws_out(w, 0x07, 0x20);                                         /* BG en 0x0000, FG en 0x1000 */

    /* tile 1 packed fila 0: idx 1..8 */
    const uint8_t row[4] = { 0x12, 0x34, 0x56, 0x78 };
    for (int i = 0; i < 4; i++) ws_poke(w, 0x4000 + 32 + i, row[i]);
    ws_poke(w, 0x0000, 1);                                         /* (0,0) tile 1 */
    ws_poke(w, 0x0002, 1); ws_poke(w, 0x0003, 0x40);               /* (1,0) tile 1 hflip */
    ws_run_frame(w);
    const uint16_t *fb = ws_video(w);
    for (int x = 0; x < 8; x++)
        CHECK(fb[x] == c565(x + 1, x + 1, x + 1), "packed px %d: %04x", x, fb[x]);
    for (int x = 0; x < 8; x++)
        CHECK(fb[8 + x] == c565(8 - x, 8 - x, 8 - x), "hflip px %d: %04x", x, fb[8 + x]);

    /* planar 4bpp: planos AA CC F0 00 -> 7 6 5 4 3 2 1 0 */
    ws_out(w, 0x60, 0xC0);
    const uint8_t pl[4] = { 0xAA, 0xCC, 0xF0, 0x00 };
    for (int i = 0; i < 4; i++) ws_poke(w, 0x4000 + 32 + i, pl[i]);
    ws_run_frame(w);
    for (int x = 0; x < 8; x++)
        CHECK(fb[x] == c565(7 - x, 7 - x, 7 - x), "planar px %d: %04x", x, fb[x]);

    /* FG: tile 2 (transparente) en (0,0) deja ver BG; tile 3 relleno de idx 1 en (1,0) tapa BG */
    ws_out(w, 0x60, 0xE0);
    for (int i = 0; i < 4; i++) ws_poke(w, 0x4000 + 32 + i, row[i]);
    for (int i = 0; i < 4; i++) ws_poke(w, 0x4000 + 96 + i, 0x11);
    ws_poke(w, 0x1000, 2); ws_poke(w, 0x1001, 0);
    ws_poke(w, 0x1002, 3); ws_poke(w, 0x1003, 0);
    ws_out(w, 0x00, 3);
    ws_run_frame(w);
    CHECK(fb[0] == c565(1, 1, 1), "FG transparente deja ver el BG: %04x", fb[0]);
    CHECK(fb[8] == c565(1, 1, 1) && fb[15] == c565(1, 1, 1), "FG opaco tapa el BG");
    CHECK(fb[16] == c565(0, 0, 0), "resto: color de fondo/tile vacio %04x", fb[16]);

    /* sprite: tile 1, paleta 9 (attr bits 9-11 = 1), encima del FG, x=100, y=0 */
    ws_out(w, 0x04, 0x0A);                                         /* OAM en 0x1400 */
    ws_out(w, 0x05, 0); ws_out(w, 0x06, 1);
    uint16_t attr = 1 | (1 << 9) | 0x2000;
    ws_poke(w, 0x1400, attr & 0xFF); ws_poke(w, 0x1401, attr >> 8);
    ws_poke(w, 0x1402, 0); ws_poke(w, 0x1403, 100);
    ws_out(w, 0x00, 7);
    ws_run_frame(w);                     /* la tabla de sprites se copia en la linea 142 de este frame... */
    ws_run_frame(w);                     /* ...y se dibuja en el siguiente (como el hardware) */
    CHECK(fb[100] == 0xF800, "sprite px 0 rojo (paleta 9 color 1): %04x", fb[100]);
    CHECK(fb[99] != 0xF800 && fb[108] != 0xF800, "sprite acotado");

    printf(fails ? "%d FALLOS\n" : "OK: video color\n", fails);
    ws_destroy(w);
    return fails != 0;
}
