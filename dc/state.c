/* wsdc - estados guardados.
 * El nucleo serializa la maquina (ws_state_save: version, CPU, RAM, SRAM/EEPROM, sonido, timers...; probado bit a bit
 * en tests/test_state.c). Aqui se comprime con zlib y se envuelve:
 *   "WSSZ", version 1, longitud sin comprimir, CRC32 sin comprimir, hora (RTC de la consola), datos zlib.
 * Cada ranura vive en memoria (guardar y cargar al instante durante la sesion) y en la VMU como "WSxxxxxxxxSn"
 * (12 caracteres: id del juego + ranura), escrita en segundo plano. Makaimura ~17 bloques, Riviera ~33.
 * Ojo: un estado incluye la partida del cartucho (SRAM): al cargar uno antiguo, esa partida vuelve a como estaba. */
#include <kos.h>
#include <arch/rtc.h>
#include <zlib.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "state.h"
#include "vmufile.h"
#include "save.h"
#include "ui.h"

#define MAGIC 0x5A535357u          /* "WSSZ" */
#define VERSION 1
#define HDR 20

typedef struct { uint8_t *pay; int len; uint32_t when; int vmu_blocks; } slot_t;
static slot_t g_slot[STATE_SLOTS];
static ws_t *g_ws;
static char g_id[16], g_title[40];
static const char *volatile g_done_msg[STATE_SLOTS];

static void put32(uint8_t *p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }
static uint32_t get32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
static void fname(int slot, char *out) { snprintf(out, 13, "%.10sS%d", g_id, slot + 1); }

void state_attach(ws_t *ws, const char *file_id, const char *title) {
    state_detach();
    g_ws = ws;
    snprintf(g_id, sizeof g_id, "%s", file_id);
    snprintf(g_title, sizeof g_title, "%s", title);
}

void state_detach(void) {
    for (int i = 0; i < STATE_SLOTS; i++) { free(g_slot[i].pay); memset(&g_slot[i], 0, sizeof g_slot[i]); }
    g_ws = NULL;
}

void state_scan(void) {
    char fn[13];
    if (vmuf_busy()) return;                                /* escribiendo: lo que se sabe ya vale */
    vmuf_dir_cache(1);                                      /* una sola lectura del directorio para las 3 ranuras */
    for (int i = 0; i < STATE_SLOTS; i++) { fname(i, fn); g_slot[i].vmu_blocks = vmuf_file_blocks(fn); }
    vmuf_dir_cache(0);
}

int state_used(int slot) { return g_slot[slot].pay != NULL || g_slot[slot].vmu_blocks > 0; }

void state_desc(int slot, char *buf, int n) {
    slot_t *s = &g_slot[slot];
    if (s->pay) {
        time_t t = (time_t)s->when;
        struct tm *tm = gmtime(&t);                         /* la RTC de la consola guarda la hora local */
        if (s->vmu_blocks) snprintf(buf, n, TR("Slot %d: %02d/%02d %02d:%02d, %d blocks", "Ranura %d: %02d/%02d %02d:%02d, %d bloques"), slot + 1, tm->tm_mday, tm->tm_mon + 1, tm->tm_hour, tm->tm_min, s->vmu_blocks);
        else snprintf(buf, n, TR("Slot %d: %02d/%02d %02d:%02d (in memory)", "Ranura %d: %02d/%02d %02d:%02d (en memoria)"), slot + 1, tm->tm_mday, tm->tm_mon + 1, tm->tm_hour, tm->tm_min);
    } else if (s->vmu_blocks) snprintf(buf, n, TR("Slot %d: on the VMU, %d blocks", "Ranura %d: en la VMU, %d bloques"), slot + 1, s->vmu_blocks);
    else snprintf(buf, n, TR("Slot %d: empty", "Ranura %d: vacía"), slot + 1);
}

static void done(int res, void *arg) {
    int slot = (int)(uintptr_t)arg;
    if (res <= 0) g_slot[slot].vmu_blocks = 0;               /* no llego a la VMU: solo esta en memoria */
    save_set_message(res > 0 ? TR("State saved to the VMU", "Estado guardado en la VMU") :
                     res < 0 ? TR("State does not fit on the VMU (kept in memory)", "El estado no cabe en la VMU (queda en memoria)")
                             : TR("Could not write the state to the VMU", "No se pudo escribir el estado en la VMU"));
}

const char *state_save(int slot) {
    static char msg[80];
    if (!g_ws) return TR("No game", "No hay juego");
    size_t sz = ws_state_save(g_ws, NULL, 0);
    uint8_t *raw = malloc(sz);
    uLongf zl = compressBound(sz);
    uint8_t *pay = malloc(HDR + zl);
    if (!raw || !pay || ws_state_save(g_ws, raw, sz) != sz) { free(raw); free(pay); return TR("Out of memory", "Sin memoria para el estado"); }
    compress2(pay + HDR, &zl, raw, sz, 1);                  /* nivel 1: casi igual de pequeno y mucho mas rapido en SH4 */
    uint32_t crc = crc32(crc32(0, Z_NULL, 0), raw, sz);
    free(raw);
    put32(pay, MAGIC); put32(pay + 4, VERSION); put32(pay + 8, (uint32_t)sz); put32(pay + 12, crc);
    put32(pay + 16, (uint32_t)rtc_unix_secs());
    slot_t *s = &g_slot[slot];
    free(s->pay);
    s->pay = pay; s->len = HDR + (int)zl; s->when = get32(pay + 16);
    printf("wsdc: estado %d: %lu -> %d bytes\n", slot + 1, (unsigned long)sz, s->len);

    /* copia en la VMU, si cabe */
    if (!vmuf_present()) { snprintf(msg, sizeof msg, TR("State %d saved (memory only: no VMU)", "Estado %d guardado (solo en memoria: no hay VMU)"), slot + 1); return msg; }
    uint8_t *file; int flen;
    char desc[40], fn[13];
    snprintf(desc, sizeof desc, "State %d: %s", slot + 1, g_title);
    if (vmuf_build("WSDC state", desc, s->pay, s->len, &file, &flen) < 0) return TR("State saved (memory only)", "Estado guardado (solo en memoria)");
    fname(slot, fn);
    vmuf_wait();                                            /* si se estaba escribiendo la partida, que acabe */
    s->vmu_blocks = (flen + 511) / 512;                     /* el hilo comprueba antes si cabe */
    if (vmuf_write_async(fn, file, flen, done, (void *)(uintptr_t)slot) < 0) return TR("State saved (memory only)", "Estado guardado (solo en memoria)");
    snprintf(msg, sizeof msg, TR("State %d saved (copying to the VMU...)", "Estado %d guardado (copiando a la VMU...)"), slot + 1);
    return msg;
}

const char *state_load(int slot, int *ok) {
    static char msg[80];
    *ok = 0;
    if (!g_ws) return TR("No game", "No hay juego");
    slot_t *s = &g_slot[slot];
    uint8_t *pay = s->pay; int len = s->len, from_vmu = 0;
    if (!pay) {
        char fn[13];
        fname(slot, fn);
        vmuf_wait();
        if (vmuf_read_payload(fn, &pay, &len) < 0) { snprintf(msg, sizeof msg, TR("Slot %d is empty", "Ranura %d vacía"), slot + 1); return msg; }
        from_vmu = 1;
    }
    const char *err = NULL;
    uint8_t *raw = NULL;
    if (len < HDR || get32(pay) != MAGIC) err = TR("Not a DreamSwan state", "No es un estado de DreamSwan");
    else if (get32(pay + 4) != VERSION) err = TR("State from another DreamSwan version", "Estado de otra versión de DreamSwan");
    else {
        uLongf rl = get32(pay + 8);
        raw = malloc(rl);
        if (!raw || uncompress(raw, &rl, pay + HDR, len - HDR) != Z_OK || rl != get32(pay + 8) ||
            crc32(crc32(0, Z_NULL, 0), raw, rl) != get32(pay + 12)) err = TR("Damaged state (CRC)", "Estado dañado (CRC)");
        else {
            int r = ws_state_load(g_ws, raw, rl);
            if (r == -2) err = TR("State from another core version", "Estado de otra versión del núcleo");
            else if (r == -3) err = TR("State from another game", "Estado de otro juego");
            else if (r < 0) err = TR("Invalid state", "Estado no válido");
        }
    }
    free(raw);
    if (from_vmu) {
        if (!err) { s->pay = pay; s->len = len; s->when = get32(pay + 16); }   /* queda en memoria para la proxima */
        else free(pay);
    }
    if (err) return err;
    *ok = 1;
    snprintf(msg, sizeof msg, TR("State %d loaded", "Estado %d cargado"), slot + 1);
    return msg;
}
