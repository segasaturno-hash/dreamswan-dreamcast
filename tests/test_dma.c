/* DMA: GDMA (incremento, decremento, origen ROM, origen SRAM abortado, ciclos) y SDMA (ritmo, repeticion). */
#include "../core/ws.h"
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FALLO: " __VA_ARGS__); printf("\n"); fails++; } } while (0)

static ws_t *mk(void) {
    static uint8_t rom[0x20000];
    memset(rom, 0xFF, sizeof rom);
    rom[0x10000] = 0xEB; rom[0x10001] = 0xFE;
    uint8_t *f = rom + 0x20000 - 16;
    f[0] = 0xEA; f[1] = f[2] = f[3] = 0; f[4] = 0xF0; f[7] = 0; f[11] = 0; f[12] = 0;
    ws_t *w = ws_create();
    ws_load_rom(w, rom, sizeof rom);
    return w;
}
static unsigned in_port(ws_t *w, unsigned port) {
    uint8_t code[2] = { 0xE4, (uint8_t)port };            /* in al, imm8 */
    uint16_t regs[8] = { 0, 0, 0, 0, 0x2000, 0, 0, 0 }, fl = 2;
    ws_test_run(w, code, 2, regs, &fl);
    return regs[0] & 0xFF;
}
static void gdma(ws_t *w, uint32_t src, unsigned dst, unsigned len, unsigned ctl) {
    ws_out(w, 0x40, src & 0xFF); ws_out(w, 0x41, (src >> 8) & 0xFF); ws_out(w, 0x42, (src >> 16) & 0x0F);
    ws_out(w, 0x44, dst & 0xFF); ws_out(w, 0x45, dst >> 8);
    ws_out(w, 0x46, len & 0xFF); ws_out(w, 0x47, len >> 8);
    ws_out(w, 0x48, ctl);
}

int main(void) {
    ws_t *w = mk();
    for (int i = 0; i < 16; i++) ws_poke(w, 0x200 + i, 0x10 + i);

    /* incremento */
    gdma(w, 0x00200, 0x0300, 16, 0x80);
    int ok = 1; for (int i = 0; i < 16; i++) if (ws_peek(w, 0x300 + i) != 0x10 + i) ok = 0;
    CHECK(ok, "GDMA incremento copia 16 bytes");
    CHECK((in_port(w, 0x48) & 0x80) == 0, "GDMA limpia el bit de activacion");
    CHECK(in_port(w, 0x46) == 0 && in_port(w, 0x47) == 0, "longitud a 0 al terminar");
    CHECK(in_port(w, 0x40) == 0x10 && in_port(w, 0x41) == 0x02, "origen avanzado a 0x210 (got %02x%02x)", in_port(w, 0x41), in_port(w, 0x40));

    /* decremento: empieza en la ultima palabra */
    for (int i = 0; i < 8; i++) ws_poke(w, 0x400 + i, 0);
    gdma(w, 0x00206, 0x0406, 8, 0xC0);
    CHECK(ws_peek(w, 0x406) == 0x16 && ws_peek(w, 0x407) == 0x17 && ws_peek(w, 0x400) == 0x10 && ws_peek(w, 0x401) == 0x11,
          "GDMA decremento: %02x %02x ... %02x %02x", ws_peek(w, 0x400), ws_peek(w, 0x401), ws_peek(w, 0x406), ws_peek(w, 0x407));

    /* origen ROM (cabecera en 0xFFFF0) */
    gdma(w, 0xFFFF0, 0x0500, 8, 0x80);
    CHECK(ws_peek(w, 0x500) == 0xEA && ws_peek(w, 0x504) == 0xF0, "GDMA desde ROM (%02x ... %02x)", ws_peek(w, 0x500), ws_peek(w, 0x504));

    /* origen SRAM: aborta sin copiar */
    for (int i = 0; i < 8; i++) ws_poke(w, 0x600 + i, 0x77);
    gdma(w, 0x10000, 0x0600, 8, 0x80);
    CHECK(ws_peek(w, 0x600) == 0x77, "GDMA desde SRAM no copia");
    CHECK((in_port(w, 0x48) & 0x80) == 0, "y aun asi se desactiva");

    /* longitud 0: sin efecto */
    gdma(w, 0x00200, 0x0700, 0, 0x80);
    CHECK(ws_peek(w, 0x700) == 0, "longitud 0 no copia");

    /* el destino puede ser la zona de tiles (0x2000+) */
    ws_out(w, 0x14, 1); ws_out(w, 0x00, 1);
    gdma(w, 0x00200, 0x2010, 16, 0x80);
    CHECK(ws_peek(w, 0x2010) == 0x10, "GDMA a la VRAM de tiles");

    ws_destroy(w);

    /* ---- SDMA a 24 kHz: un byte cada 128 ciclos = 2 por linea ---- */
    w = mk();
    for (int i = 0; i < 8; i++) ws_poke(w, 0x200 + i, 0xA0 + i);
    ws_out(w, 0x4A, 0x00); ws_out(w, 0x4B, 0x02); ws_out(w, 0x4C, 0);
    ws_out(w, 0x4E, 8); ws_out(w, 0x4F, 0); ws_out(w, 0x50, 0);
    ws_out(w, 0x52, 0x80 | 3);                                  /* activar, canal 2, 24 kHz, un solo disparo */
    CHECK(in_port(w, 0x89) == 0, "antes de ejecutar no se ha enviado nada");
    ws_run_frame(w);
    CHECK(in_port(w, 0x89) == 0xA7, "ultimo byte enviado al canal 2 (got %02x)", in_port(w, 0x89));
    CHECK((in_port(w, 0x52) & 0x80) == 0, "SDMA de un disparo se desactiva");

    /* 4 kHz: un byte cada 768 ciclos = 1 cada 3 lineas; en un frame (159 lineas) sobran de sobra para 8 bytes */
    for (int i = 0; i < 8; i++) ws_poke(w, 0x200 + i, 0x50 + i);
    ws_out(w, 0x89, 0);
    ws_out(w, 0x52, 0x80 | 0);
    ws_run_frame(w);
    CHECK(in_port(w, 0x89) == 0x57 && (in_port(w, 0x52) & 0x80) == 0, "SDMA a 4 kHz completa 8 bytes en un frame (%02x)", in_port(w, 0x89));

    /* ritmo exacto a 4 kHz: 1 byte cada 768 ciclos. En 144 lineas (36864 ciclos) salen 48 bytes -> el ultimo es el indice 47 */
    for (int i = 0; i < 256; i++) ws_poke(w, 0x300 + i, i);
    ws_out(w, 0x4A, 0x00); ws_out(w, 0x4B, 0x03); ws_out(w, 0x4C, 0);
    ws_out(w, 0x4E, 0); ws_out(w, 0x4F, 1); ws_out(w, 0x50, 0);   /* 256 bytes */
    ws_out(w, 0x89, 0xEE);
    ws_out(w, 0x52, 0x80 | 0);
    ws_run_visible(w);
    CHECK(in_port(w, 0x89) == 47, "ritmo 4 kHz: tras 144 lineas el ultimo byte es 47 (got %u)", in_port(w, 0x89));
    ws_out(w, 0x52, 0x00);
    ws_out(w, 0x4A, 0x00); ws_out(w, 0x4B, 0x02);

    /* repeticion: no se desactiva */
    ws_out(w, 0x4E, 4); ws_out(w, 0x4F, 0); ws_out(w, 0x50, 0);
    ws_out(w, 0x52, 0x80 | 0x08 | 3);
    ws_run_frame(w); ws_run_frame(w);
    CHECK((in_port(w, 0x52) & 0x80) != 0, "SDMA con repeticion sigue activo");

    /* longitud 0: no se activa */
    ws_out(w, 0x4E, 0); ws_out(w, 0x4F, 0); ws_out(w, 0x50, 0);
    ws_out(w, 0x52, 0x80 | 3);
    CHECK((in_port(w, 0x52) & 0x80) == 0, "SDMA con longitud 0 no se activa");

    ws_destroy(w);
    printf(fails ? "%d FALLOS\n" : "OK: DMA\n", fails);
    return fails != 0;
}
