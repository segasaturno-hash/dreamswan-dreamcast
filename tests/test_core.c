/* Prueba sintetica del nucleo: CPU, rep stos, IRQ de vblank y render de un tile mono. */
#include "../core/ws.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FALLO: " __VA_ARGS__); printf("\n"); fails++; } } while (0)

static uint16_t gray(int s) { int n = 15 - s; return (uint16_t)(((n * 31 / 15) << 11) | ((n * 63 / 15) << 5) | (n * 31 / 15)); }

int main(void) {
    static uint8_t rom[0x20000];
    memset(rom, 0xFF, sizeof rom);
    uint8_t *code = rom + 0x10000;               /* F000:0000 */
    static const uint8_t prog[] = {
        0xB8, 0x34, 0x12,       /* mov ax,0x1234 */
        0xBB, 0xFF, 0x00,       /* mov bx,0xFF */
        0x01, 0xD8,             /* add ax,bx */
        0xA3, 0x00, 0x01,       /* mov [0x100],ax */
        0xBC, 0x00, 0x20,       /* mov sp,0x2000 */
        0x50, 0x59,             /* push ax / pop cx */
        0x89, 0x0E, 0x02, 0x01, /* mov [0x102],cx */
        0xB9, 0x05, 0x00,       /* mov cx,5 */
        0x31, 0xC0,             /* xor ax,ax */
        0x05, 0x03, 0x00,       /* add ax,3 */
        0xE2, 0xFB,             /* loop -5 */
        0xA3, 0x04, 0x01,       /* mov [0x104],ax */
        0xBF, 0x00, 0x03,       /* mov di,0x300 */
        0xB9, 0x04, 0x00,       /* mov cx,4 */
        0xB8, 0xAA, 0x55,       /* mov ax,0x55AA */
        0xFC, 0xF3, 0xAB,       /* cld; rep stosw */
        0xC7, 0x06, 0x98, 0x00, 0x00, 0x01, /* mov word [0x98],0x0100 */
        0xC7, 0x06, 0x9A, 0x00, 0x00, 0xF0, /* mov word [0x9A],0xF000 */
        0xB0, 0x20, 0xE6, 0xB0, /* out B0,0x20 (base IRQ) */
        0xB0, 0x40, 0xE6, 0xB2, /* enable vblank */
        0xFB,                   /* sti */
        0xF4, 0xEB, 0xFD        /* hlt; jmp -3 */
    };
    memcpy(code, prog, sizeof prog);
    static const uint8_t handler[] = {
        0xFF, 0x06, 0x10, 0x01, /* inc word [0x110] */
        0xB0, 0x40, 0xE6, 0xB6, /* ack */
        0xCF                    /* iret */
    };
    memcpy(code + 0x100, handler, sizeof handler);
    uint8_t *foot = rom + 0x20000 - 16;
    foot[0] = 0xEA; foot[1] = 0; foot[2] = 0; foot[3] = 0; foot[4] = 0xF0;
    foot[7] = 0; foot[12] = 0;   /* mono, horizontal */

    ws_t *w = ws_create();
    CHECK(ws_load_rom(w, rom, sizeof rom) == 0, "carga de ROM");
    ws_run_frame(w); ws_run_frame(w); ws_run_frame(w);

    CHECK(ws_peek(w, 0x100) == 0x33 && ws_peek(w, 0x101) == 0x13, "add ax,bx -> 0x1333");
    CHECK(ws_peek(w, 0x102) == 0x33 && ws_peek(w, 0x103) == 0x13, "push/pop");
    CHECK(ws_peek(w, 0x104) == 15, "loop 5x add 3 = 15 (got %d)", ws_peek(w, 0x104));
    for (int i = 0; i < 8; i++)
        CHECK(ws_peek(w, 0x300 + i) == ((i & 1) ? 0x55 : 0xAA), "rep stosw byte %d", i);
    CHECK(ws_peek(w, 0x110) == 3, "3 vblank IRQ en 3 frames (got %d)", ws_peek(w, 0x110));

    /* Video: tile 1 con fila 0 = indice 1 en toda la fila, mapa BG en 0x0000 */
    ws_out(w, 0x14, 1);
    ws_out(w, 0x00, 1);
    ws_out(w, 0x07, 0);
    ws_out(w, 0x20, 0x30);            /* paleta 0: c0=shade0, c1=shade3 */
    ws_poke(w, 0x2000 + 16, 0xFF);    /* tile 1, fila 0, plano 0 */
    ws_poke(w, 0x0000, 1);            /* entrada de mapa (0,0) -> tile 1 */
    ws_run_frame(w);
    const uint16_t *fb = ws_video(w);
    CHECK(fb[0] == gray(3), "pixel (0,0) = gris shade 3 (got %04x, esperado %04x)", fb[0], gray(3));
    CHECK(fb[7] == gray(3), "pixel (7,0)");
    CHECK(fb[8] == 0xFFFF, "pixel (8,0) blanco (got %04x)", fb[8]);
    CHECK(fb[WS_STRIDE] == 0xFFFF, "pixel (0,1) blanco (got %04x)", fb[WS_STRIDE]);

    printf(fails ? "%d FALLOS\n" : "OK: todas las pruebas pasan\n", fails);
    ws_destroy(w);
    return fails != 0;
}
