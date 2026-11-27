/* EEPROM: cartucho 1 Kbit (6 bits de direccion), 16 Kbit (10 bits), EWEN/EWDS/ERASE, e interna con proteccion. */
#include "../core/ws.h"
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FALLO: " __VA_ARGS__); printf("\n"); fails++; } } while (0)

static ws_t *mk(int color, int save_type) {
    static uint8_t rom[0x20000];
    memset(rom, 0xFF, sizeof rom);
    rom[0x10000] = 0xEB; rom[0x10001] = 0xFE;
    uint8_t *f = rom + 0x20000 - 16;
    f[0] = 0xEA; f[1] = f[2] = f[3] = 0; f[4] = 0xF0; f[7] = color; f[11] = save_type; f[12] = 0;
    ws_t *w = ws_create();
    ws_load_rom(w, rom, sizeof rom);
    return w;
}
static void cmd(ws_t *w, unsigned c, unsigned ctl) { ws_out(w, 0xC6, c & 0xFF); ws_out(w, 0xC7, c >> 8); ws_out(w, 0xC8, ctl); }
static void data(ws_t *w, unsigned d) { ws_out(w, 0xC4, d & 0xFF); ws_out(w, 0xC5, d >> 8); }
/* lectura por puertos: se usa ws_out/ws_poke; para leer puertos hace falta una instruccion IN, asi que se ejecuta una */
static unsigned in_port(ws_t *w, unsigned port) {
    static const uint8_t code_tpl[] = { 0xE5, 0x00 };     /* in ax, imm8 */
    uint8_t code[2] = { code_tpl[0], (uint8_t)port };
    uint16_t regs[8] = { 0, 0, 0, 0, 0x2000, 0, 0, 0 }, fl = 2;
    ws_test_run(w, code, 2, regs, &fl);
    return regs[0];
}

int main(void) {
    /* ---- cartucho 1 Kbit (tipo 0x10) ---- */
    ws_t *w = mk(0, 0x10);
    size_t sz; uint8_t *sv = ws_save_data(w, &sz);
    CHECK(sv && sz == 128, "tipo 0x10 -> 128 bytes (got %zu)", sz);
    cmd(w, 0x0145, 0x20); data(w, 0xBEEF);                  /* WRITE sin EWEN: ignorado */
    cmd(w, 0x0145, 0x20);
    CHECK(sv[10] == 0xFF && sv[11] == 0xFF, "escritura sin EWEN ignorada");
    cmd(w, 0x0130, 0x40);                                   /* EWEN */
    data(w, 0xBEEF); cmd(w, 0x0145, 0x20);                  /* WRITE addr 5 */
    CHECK(sv[10] == 0xEF && sv[11] == 0xBE, "WRITE addr 5: %02x %02x", sv[10], sv[11]);
    cmd(w, 0x0185, 0x10);                                   /* READ addr 5 */
    CHECK(in_port(w, 0xC4) == 0xBEEF, "READ addr 5 = %04x", in_port(w, 0xC4));
    CHECK((in_port(w, 0xC8) & 3) == 3, "estado listo");
    cmd(w, 0x0100, 0x40);                                   /* EWDS */
    data(w, 0x1234); cmd(w, 0x0146, 0x20);                  /* WRITE addr 6: ignorado */
    cmd(w, 0x0186, 0x10);
    CHECK(in_port(w, 0xC4) == 0xFFFF, "escritura tras EWDS ignorada (%04x)", in_port(w, 0xC4));
    cmd(w, 0x0130, 0x40);                                   /* EWEN */
    cmd(w, 0x01C5, 0x40);                                   /* ERASE addr 5 */
    cmd(w, 0x0185, 0x10);
    CHECK(in_port(w, 0xC4) == 0xFFFF, "ERASE addr 5 (%04x)", in_port(w, 0xC4));
    data(w, 0xA5A5); cmd(w, 0x0110, 0x20);                  /* WRAL (sub 01 -> bits 5-4 = 01) */
    cmd(w, 0x0183, 0x10);
    CHECK(in_port(w, 0xC4) == 0xA5A5, "WRAL (%04x)", in_port(w, 0xC4));
    cmd(w, 0x0120, 0x40);                                   /* ERAL */
    cmd(w, 0x0183, 0x10);
    CHECK(in_port(w, 0xC4) == 0xFFFF, "ERAL (%04x)", in_port(w, 0xC4));
    cmd(w, 0x0185, 0x30);                                   /* dos bits de operacion: no hace nada */
    ws_destroy(w);

    /* ---- cartucho 16 Kbit (tipo 0x20, 10 bits de direccion) ---- */
    w = mk(0, 0x20);
    sv = ws_save_data(w, &sz);
    CHECK(sz == 2048, "tipo 0x20 -> 2048 bytes");
    cmd(w, 0x1300, 0x40);                                   /* EWEN: 0001 11 00 0000 0000 */
    data(w, 0x1357); cmd(w, 0x1000 | (1 << 10) | 0x155, 0x20);
    CHECK(sv[0x2AA] == 0x57 && sv[0x2AB] == 0x13, "WRITE addr 0x155 en 16 Kbit");
    cmd(w, 0x1000 | (2 << 10) | 0x155, 0x10);
    CHECK(in_port(w, 0xC4) == 0x1357, "READ addr 0x155 (%04x)", in_port(w, 0xC4));
    ws_destroy(w);

    /* ---- sin EEPROM: el estado no debe fingir una ---- */
    w = mk(0, 0x00);
    sv = ws_save_data(w, &sz);
    CHECK(sv == NULL && sz == 0, "sin guardado");
    ws_destroy(w);

    /* ---- SRAM por tipo ---- */
    w = mk(0, 0x03);
    sv = ws_save_data(w, &sz);
    CHECK(sv && sz == 131072, "tipo 0x03 -> SRAM de 128 KB (%zu)", sz);
    ws_destroy(w);

    /* ---- EEPROM interna color con proteccion ---- */
    w = mk(1, 0x00);
    uint8_t *ie = ws_ieeprom(w, &sz);
    CHECK(sz == 2048, "interna color 2048 bytes");
    ws_out(w, 0xBA, 0x34); ws_out(w, 0xBB, 0x12);
    ws_out(w, 0xBC, 0x10); ws_out(w, 0xBD, 0x00); ws_out(w, 0xBE, 0x20);     /* WRITE palabra 0x10 */
    CHECK(ie[0x20] == 0x34 && ie[0x21] == 0x12, "interna WRITE");
    ws_out(w, 0xBE, 0x80);                                                   /* proteger */
    CHECK((in_port(w, 0xBE) & 0x80) != 0, "estado: protegida");
    ws_out(w, 0xBA, 0x78); ws_out(w, 0xBB, 0x56);
    ws_out(w, 0xBC, 0x11); ws_out(w, 0xBE, 0x20);                            /* palabra 0x11 = byte 0x22 < 0x60: permitido */
    CHECK(ie[0x22] == 0x78 && ie[0x23] == 0x56, "interna: primeros 96 bytes escribibles con proteccion");
    uint8_t b80 = ie[0x80], b81 = ie[0x81];                                  /* valor inicial (0 en Color, como Mednafen) */
    ws_out(w, 0xBC, 0x40); ws_out(w, 0xBE, 0x20);                            /* palabra 0x40 = byte 0x80: bloqueado */
    CHECK(ie[0x80] == b80 && ie[0x81] == b81, "interna: >= 0x60 bloqueado con proteccion");
    ws_out(w, 0xBC, 0x10); ws_out(w, 0xBE, 0x10);
    CHECK(in_port(w, 0xBA) == 0x1234, "interna READ (%04x)", in_port(w, 0xBA));
    ws_destroy(w);

    printf(fails ? "%d FALLOS\n" : "OK: EEPROM\n", fails);
    return fails != 0;
}
