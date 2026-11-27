/* wsdc - partidas en la VMU.
 * Fichero "WS" + CRC32 de la ROM (10 caracteres, cabe en los 12 de la VMU), con cabecera VMS (icono y titulo, que se
 * ven en el gestor de memoria de la consola). Contenido comprimido con zlib:
 *   'W' 'S' 'D' 'C', version, longitud de la partida del cartucho (SRAM o EEPROM), longitud de la EEPROM interna,
 *   CRC32 de los datos sin comprimir, y luego los datos comprimidos.
 * Se guarda solo: cuando el juego escribe en su memoria de partida (contador del nucleo) y pasan 2 s sin mas
 * escrituras (como mucho uno cada 20 s); tambien al abrir el menu, cambiar de ROM o salir. Si los datos no han
 * cambiado no se toca la VMU. La escritura va en segundo plano (dc/vmufile.c).
 * Permiso: con "Partidas en la VMU = Preguntar" (por defecto) un juego que aun no tiene fichero en la VMU no lo crea
 * sin preguntar (save_needs_answer / save_answer). Si ya lo tiene, se entiende que el usuario dijo que si. */
#include <kos.h>
#include <zlib.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "save.h"
#include "vmufile.h"
#include "ui.h"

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
static int g_have_file;           /* este juego ya tiene partida en la VMU (o el usuario acepto crearla) */
static int g_declined, g_ask;     /* dijo que no en esta sesion / hay que preguntarle */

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
    g_have_file = g_declined = g_ask = 0;
}

const char *save_file_id(void) { return g_file; }
const char *save_title(void) { return g_title; }

int save_load(void) {
    if (!g_ws) return 0;
    if (!vmuf_present()) return 0;
    uint8_t *pay = NULL; int plen = 0;
    if (vmuf_read_payload(g_file, &pay, &plen) < 0) return 0;          /* no hay partida de este juego */
    g_have_file = 1;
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
    g_msg = ok ? TR("Game save loaded from the VMU", "Partida cargada de la VMU") : TR("Damaged game save on the VMU", "Partida de la VMU dañada");
    free(pay);
    g_counter = ws_save_counter(g_ws);
    return ok;
}

static void done(int res, void *arg) {
    if (res > 0) { g_saved_crc = (uint32_t)(uintptr_t)arg; g_msg = TR("Game saved to the VMU", "Partida guardada en la VMU"); }
    else { g_msg = res < 0 ? TR("Not enough free blocks on the VMU", "La partida no cabe en la VMU: libera bloques")
                           : TR("Could not write to the VMU", "No se pudo guardar en la VMU"); g_dirty = 1; }
}

/* Comprime la partida actual en un paquete VMS. 0 = ok. */
static int build(uint32_t crc, uint8_t **file, int *flen) {
    size_t cl, il;
    uint8_t *c = ws_save_data(g_ws, &cl), *ie = ws_ieeprom(g_ws, &il);
    uLong rawlen = cl + il;
    uint8_t *raw = malloc(rawlen), *pay = malloc(HDR + compressBound(rawlen));
    if (!raw || !pay) { free(raw); free(pay); return -1; }
    if (cl) memcpy(raw, c, cl);
    if (il) memcpy(raw + cl, ie, il);
    uLongf zl = compressBound(rawlen);
    compress2(pay + HDR, &zl, raw, rawlen, 9);
    put32(pay, MAGIC); put32(pay + 4, VERSION); put32(pay + 8, cl); put32(pay + 12, il); put32(pay + 16, crc);
    int r = vmuf_build("WSDC save", g_title, pay, HDR + (int)zl, file, flen);
    printf("wsdc: partida %s (%lu -> %lu bytes)\n", g_file, (unsigned long)rawlen, (unsigned long)zl);
    free(raw); free(pay);
    return r;
}

/* Bloques que ocuparia la partida (para la pregunta). */
int save_blocks(void) {
    uint8_t *file; int flen;
    if (!g_ws || build(raw_crc(), &file, &flen) < 0) return 0;
    free(file);
    return (flen + 511) / 512;
}

static void save_now(int force) {
    if (!g_ws) return;
    if (vmuf_busy()) { g_dirty = 1; return; }               /* aun escribiendo otra cosa: luego */
    uint32_t crc = raw_crc();
    if (crc == g_saved_crc && !force) { g_dirty = 0; return; }   /* nada nuevo */
    if (!force && !g_have_file) {                           /* sin fichero de este juego: depende del ajuste */
        if (g_set.vmu_save == VMU_NEVER) { g_dirty = 0; return; }
        if (g_set.vmu_save == VMU_ASK) {
            if (!g_declined && vmuf_present()) g_ask = 1;   /* el bucle del juego pregunta (save_needs_answer) */
            g_dirty = 0;
            return;
        }
    }
    g_dirty = 0;
    if (!vmuf_present()) { g_msg = TR("No VMU: the game save was not copied", "No hay VMU: la partida no se ha guardado"); return; }
    uint8_t *file; int flen;
    if (build(crc, &file, &flen) < 0) { g_msg = TR("Out of memory", "Sin memoria para guardar"); g_dirty = 1; return; }
    g_have_file = 1;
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
        save_now(0);
    }
}

void save_flush(void) {
    if (!g_ws) return;
    if (g_dirty || ws_save_counter(g_ws) != g_counter) { g_counter = ws_save_counter(g_ws); save_now(0); }
}

/* Menu "Copiar partida a la VMU": con permiso explicito, aunque no haya cambios. */
const char *save_force(void) {
    if (!g_ws) return NULL;
    if (!vmuf_present()) return TR("No VMU found", "No hay VMU");
    vmuf_wait();
    g_have_file = 1; g_declined = 0; g_ask = 0;
    save_now(1);
    return TR("Copying game save to the VMU...", "Copiando la partida a la VMU...");
}

int save_needs_answer(void) { return g_ask; }
void save_answer(int yes) {
    g_ask = 0;
    if (yes) { g_have_file = 1; save_now(1); }
    else { g_declined = 1; g_msg = TR("Not copied. Pause menu: Copy game save to VMU", "No copiada. Menú: Copiar partida a la VMU"); }
}

const char *save_take_message(void) { const char *m = g_msg; g_msg = NULL; return m; }
void save_set_message(const char *m) { g_msg = m; }
