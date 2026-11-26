/* wsdc - partidas en la VMU.
 * Fichero "WS" + CRC32 de la ROM (10 caracteres, cabe en los 12 de la VMU), con cabecera VMS (icono y titulo, que se
 * ven en el gestor de memoria de la consola). Contenido comprimido con zlib:
 *   'W' 'S' 'D' 'C', version, longitud de la partida del cartucho (SRAM o EEPROM), longitud de la EEPROM interna,
 *   CRC32 de los datos sin comprimir, y luego los datos comprimidos.
 * Se guarda solo: cuando el juego escribe en su memoria de partida (contador del nucleo) y pasan 2 s sin mas
 * escrituras (como mucho uno cada 20 s); tambien al abrir el menu, cambiar de ROM o salir. Si los datos no han
 * cambiado no se toca la VMU. La escritura va en segundo plano (dc/vmufile.c). */
#include <kos.h>
#include <zlib.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "save.h"
#include "vmufile.h"

#define MAGIC 0x43445357u          /* "WSDC" en little endian */
#define VERSION 1
#define HDR 20

static ws_t *g_ws;
static char g_file[16], g_title[40];
static uint32_t g_counter;
static volatile uint32_t g_saved_crc;
static uint64_t g_last_change, g_first_dirty, g_last_save;
static volatile int g_dirty;
static const char *volatile g_msg;

static void put32(uint8_t *p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }
static uint32_t get32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }

/* Datos de partida del juego actual: cartucho y EEPROM interna seguidos. */
static uint32_t raw_crc(void) {
    size_t cl, il;
    uint8_t *c = ws_save_data(g_ws, &cl), *ie = ws_ieeprom(g_ws, &il);
    uint32_t crc = crc32(0, Z_NULL, 0);
    if (cl) crc = crc32(crc, c, cl);
    if (il) crc = crc32(crc, ie, il);
    return crc;
}

void save_attach(ws_t *ws, const uint8_t *rom, size_t rom_len, const char *title) {
    g_ws = ws;
    uint32_t crc = crc32(crc32(0, Z_NULL, 0), rom, rom_len);
    snprintf(g_file, sizeof g_file, "WS%08lX", (unsigned long)crc);
    snprintf(g_title, sizeof g_title, "%s", title);
    g_counter = ws_save_counter(ws);
    g_dirty = 0; g_saved_crc = raw_crc();
    g_msg = NULL;
}

const char *save_file_id(void) { return g_file; }
const char *save_title(void) { return g_title; }

int save_load(void) {
    if (!g_ws) return 0;
    if (!vmuf_present()) { g_msg = "No hay VMU: la partida no se guardará"; return 0; }
    uint8_t *pay = NULL; int plen = 0;
    if (vmuf_read_payload(g_file, &pay, &plen) < 0) return 0;          /* no hay partida de este juego */
    int ok = 0;
    if (plen >= HDR && get32(pay) == MAGIC) {
        uint32_t cl = get32(pay + 8), il = get32(pay + 12), crc = get32(pay + 16);
        size_t cur_cl, cur_il;
        uint8_t *c = ws_save_data(g_ws, &cur_cl), *ie = ws_ieeprom(g_ws, &cur_il);
        uLongf rawlen = cl + il;
        uint8_t *raw = malloc(rawlen ? rawlen : 1);
        ok = raw && uncompress(raw, &rawlen, pay + HDR, plen - HDR) == Z_OK && rawlen == cl + il &&
             crc32(crc32(0, Z_NULL, 0), raw, rawlen) == crc;
        if (ok) {
            if (cl == cur_cl && cl) memcpy(c, raw, cl);
            if (il == cur_il && il) memcpy(ie, raw + cl, il);
            g_saved_crc = raw_crc();
        }
        free(raw);
    }
    g_msg = ok ? "Partida cargada de la VMU" : "Partida de la VMU dañada";
    free(pay);
    g_counter = ws_save_counter(g_ws);
    return ok;
}

static void done(int res, void *arg) {
    if (res > 0) { g_saved_crc = (uint32_t)(uintptr_t)arg; g_msg = "Partida guardada en la VMU"; }
    else { g_msg = res < 0 ? "La partida no cabe en la VMU: libera bloques" : "No se pudo guardar en la VMU"; g_dirty = 1; }
}

static void save_now(void) {
    size_t cl, il;
    if (!g_ws) return;
    if (vmuf_busy()) { g_dirty = 1; return; }               /* aun escribiendo otra cosa: luego */
    uint32_t crc = raw_crc();
    g_dirty = 0;
    if (crc == g_saved_crc) return;                         /* nada nuevo */
    if (!vmuf_present()) { g_msg = "No hay VMU: la partida no se ha guardado"; return; }
    uint8_t *c = ws_save_data(g_ws, &cl), *ie = ws_ieeprom(g_ws, &il);
    uLong rawlen = cl + il;
    uint8_t *raw = malloc(rawlen), *pay = malloc(HDR + compressBound(rawlen));
    if (!raw || !pay) { free(raw); free(pay); g_msg = "Sin memoria para guardar"; return; }
    if (cl) memcpy(raw, c, cl);
    if (il) memcpy(raw + cl, ie, il);
    uLongf zl = compressBound(rawlen);
    compress2(pay + HDR, &zl, raw, rawlen, 9);
    put32(pay, MAGIC); put32(pay + 4, VERSION); put32(pay + 8, cl); put32(pay + 12, il); put32(pay + 16, crc);
    uint8_t *file; int flen;
    int ok = vmuf_build("WSDC partida", g_title, pay, HDR + (int)zl, &file, &flen) == 0;
    printf("wsdc: guardar %s (%lu -> %lu bytes)\n", g_file, (unsigned long)rawlen, (unsigned long)zl);
    free(raw); free(pay);
    if (!ok) { g_msg = "No se pudo preparar la partida"; g_dirty = 1; return; }
    if (vmuf_write_async(g_file, file, flen, done, (void *)(uintptr_t)crc) < 0) g_dirty = 1;
}

/* Al cambiar de ROM o salir: lo pendiente se escribe y se espera a que termine. */
void save_detach(void) {
    vmuf_wait();
    save_flush();
    vmuf_wait();
    g_ws = NULL;
}

/* Automatico: 2 s sin escrituras (o 60 s seguidos escribiendo) y como mucho uno cada 20 s, porque hay juegos que
 * tocan su memoria de partida a menudo mientras se juega. */
void save_poll(void) {
    if (!g_ws) return;
    uint32_t c = ws_save_counter(g_ws);
    uint64_t now = timer_ms_gettime64();
    if (c != g_counter) {
        if (!g_dirty) g_first_dirty = now;
        g_counter = c; g_dirty = 1; g_last_change = now;
    } else if (g_dirty && (now - g_last_change >= 2000 || now - g_first_dirty >= 60000) && now - g_last_save >= 20000) {
        g_last_save = now;
        save_now();
    }
}

void save_flush(void) {
    if (!g_ws) return;
    if (g_dirty || ws_save_counter(g_ws) != g_counter) { g_counter = ws_save_counter(g_ws); save_now(); }
}

const char *save_take_message(void) { const char *m = g_msg; g_msg = NULL; return m; }
void save_set_message(const char *m) { g_msg = m; }
