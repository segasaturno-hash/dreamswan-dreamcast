/* wsdc - partidas en la VMU.
 * Fichero "WS" + CRC32 de la ROM (10 caracteres, cabe en los 12 de la VMU), con cabecera VMS (icono y titulo, que se
 * ven en el gestor de memoria de la consola). Contenido comprimido con zlib:
 *   'W' 'S' 'D' 'C', version, longitud de la partida del cartucho (SRAM o EEPROM), longitud de la EEPROM interna,
 *   CRC32 de los datos sin comprimir, y luego los datos comprimidos.
 * Se guarda solo: cuando el juego escribe en su memoria de partida (contador del nucleo) y pasan 2 s sin mas
 * escrituras; tambien al abrir el menu, cambiar de ROM o salir. Si los datos no han cambiado no se toca la VMU.
 * Mientras se escribe se suspende el audio (la escritura para la emulacion unas decimas). */
#include <kos.h>
#include <dc/vmu_pkg.h>
#include <zlib.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "save.h"
#include "audio.h"

#define MAGIC 0x43445357u          /* "WSDC" en little endian */
#define VERSION 1
#define HDR 20

static ws_t *g_ws;
static char g_file[16], g_title[40];
static uint32_t g_counter, g_saved_crc;
static uint64_t g_last_change;
static int g_dirty, g_has_saved;
static const char *g_msg;
static void wait_writer(void);

/* --- icono de 32x32 a 16 colores: "WS" blanco sobre azul con un marco --- */
static const char *icon_rows[] = {
    "................................",
    ".111111111111111111111111111111.",
    ".1............................1.",
    ".1............................1.",
    ".1..22...22...22....222222....1.",
    ".1..22...22...22...22....22...1.",
    ".1..22...22...22...22.........1.",
    ".1..22...22...22...22.........1.",
    ".1..22..2222..22....222222....1.",
    ".1..22.22..22.22.........22...1.",
    ".1..2222....2222.........22...1.",
    ".1..222......222...22....22...1.",
    ".1..22........22....222222....1.",
    ".1............................1.",
    ".1..333333333333333333333333..1.",
    ".1............................1.",
    ".1..2222..2222.....2222..2222.1.",
    ".1..2...2.2........2...2.2....1.",
    ".1..2...2.2........2...2.2....1.",
    ".1..2...2.2........2...2.2....1.",
    ".1..2222..2222.....2222..2222.1.",
    ".1............................1.",
    ".1............................1.",
    ".1............................1.",
    ".1............................1.",
    ".1............................1.",
    ".1............................1.",
    ".1............................1.",
    ".1............................1.",
    ".1............................1.",
    ".111111111111111111111111111111.",
    "................................",
};

static void make_icon(vmu_pkg_t *pkg, uint8_t *icon) {
    pkg->icon_pal[0] = 0xF248;   /* azul */
    pkg->icon_pal[1] = 0xF8AF;   /* marco */
    pkg->icon_pal[2] = 0xFFFF;   /* blanco */
    pkg->icon_pal[3] = 0xFFC4;   /* amarillo */
    for (int i = 4; i < 16; i++) pkg->icon_pal[i] = 0xF000;
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x += 2) {
            int a = icon_rows[y][x] == '.' ? 0 : icon_rows[y][x] - '0';
            int b = icon_rows[y][x + 1] == '.' ? 0 : icon_rows[y][x + 1] - '0';
            icon[y * 16 + x / 2] = (uint8_t)((a << 4) | b);
        }
    pkg->icon_cnt = 1;
    pkg->icon_anim_speed = 0;
    pkg->icon_data = icon;
}

/* Primera VMU conectada ("/vmu/a1" = puerto A, ranura 1). */
static int vmu_path(char *out, size_t n) {
    maple_device_t *dev = maple_enum_type(0, MAPLE_FUNC_MEMCARD);
    if (!dev) return 0;
    snprintf(out, n, "/vmu/%c%d", 'a' + dev->port, dev->unit);
    return 1;
}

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
    strncpy(g_title, title, sizeof g_title - 1);
    g_title[sizeof g_title - 1] = 0;
    g_counter = ws_save_counter(ws);
    g_dirty = 0; g_has_saved = 0; g_saved_crc = raw_crc();
    g_msg = NULL;
}

/* Al cambiar de ROM o salir: lo pendiente se escribe y se espera a que termine. */
void save_detach(void) {
    wait_writer();
    save_flush();
    wait_writer();
    g_ws = NULL;
}

int save_load(void) {
    char dir[16], path[40];
    if (!g_ws) return 0;
    if (!vmu_path(dir, sizeof dir)) { g_msg = "No hay VMU: la partida no se guardará"; return 0; }
    snprintf(path, sizeof path, "%s/%s", dir, g_file);
    /* O_META: el fichero completo, con su cabecera VMS (sin el, fs_vmu la quita al leer y pone la suya al escribir) */
    file_t f = fs_open(path, O_RDONLY | O_META);
    if (f == FILEHND_INVALID) return 0;
    size_t n = fs_total(f);
    uint8_t *buf = malloc(n);
    int ok = buf && fs_read(f, buf, n) == (ssize_t)n;
    fs_close(f);
    vmu_pkg_t pkg;
    if (!ok || vmu_pkg_parse(buf, n, &pkg) < 0 || pkg.data_len < HDR || get32(pkg.data) != MAGIC) {
        free(buf); g_msg = "Partida de la VMU no válida"; return 0;
    }
    const uint8_t *h = pkg.data;
    uint32_t cl = get32(h + 8), il = get32(h + 12), crc = get32(h + 16);
    size_t cur_cl, cur_il;
    uint8_t *c = ws_save_data(g_ws, &cur_cl), *ie = ws_ieeprom(g_ws, &cur_il);
    uLongf rawlen = cl + il;
    uint8_t *raw = malloc(rawlen ? rawlen : 1);
    ok = raw && uncompress(raw, &rawlen, h + HDR, pkg.data_len - HDR) == Z_OK && rawlen == cl + il &&
         crc32(crc32(0, Z_NULL, 0), raw, rawlen) == crc;
    if (ok) {
        if (cl == cur_cl && cl) memcpy(c, raw, cl);
        if (il == cur_il && il) memcpy(ie, raw + cl, il);
        g_saved_crc = raw_crc();
        g_has_saved = 1;
        g_msg = "Partida cargada de la VMU";
    } else g_msg = "Partida de la VMU dañada";
    free(raw); free(buf);
    g_counter = ws_save_counter(g_ws);
    return ok;
}

/* La escritura en la VMU tarda ~1 s (cada bloque son varias transacciones Maple, mas tabla y directorio): va en un
 * hilo aparte con su propia copia del paquete, y el juego y el sonido siguen mientras tanto. */
typedef struct { uint8_t *file; int flen; char path[40]; uint32_t crc; } job_t;
static kthread_t *g_thd;
static volatile int g_busy;

static void *writer(void *arg) {
    job_t *j = arg;
    uint64_t t0 = timer_ms_gettime64();
    fs_unlink(j->path);
    file_t f = fs_open(j->path, O_WRONLY | O_CREAT | O_TRUNC | O_META);   /* paquete VMS ya montado */
    int ok = f != FILEHND_INVALID && fs_write(f, j->file, j->flen) == j->flen;
    if (f != FILEHND_INVALID) fs_close(f);
    printf("wsdc: escritura en la VMU (%s): %d bytes en %llu ms: %s\n", j->path, j->flen,
           (unsigned long long)(timer_ms_gettime64() - t0), ok ? "ok" : "error");
    if (ok) { g_saved_crc = j->crc; g_has_saved = 1; g_msg = "Partida guardada en la VMU"; }
    else { g_msg = "No se pudo guardar: ¿VMU llena?"; g_dirty = 1; }   /* se reintentara */
    free(j->file); free(j);
    g_busy = 0;
    return NULL;
}

static void wait_writer(void) {
    if (g_thd) { thd_join(g_thd, NULL); g_thd = NULL; }
}

static void save_now(void) {
    char dir[16];
    size_t cl, il;
    if (!g_ws) return;
    if (g_busy) { g_dirty = 1; return; }                    /* aun escribiendo la anterior: luego */
    wait_writer();
    uint32_t crc = raw_crc();
    g_dirty = 0;
    if (crc == g_saved_crc) return;                         /* nada nuevo */
    if (!vmu_path(dir, sizeof dir)) { g_msg = "No hay VMU: la partida no se ha guardado"; return; }
    uint8_t *c = ws_save_data(g_ws, &cl), *ie = ws_ieeprom(g_ws, &il);
    uLong rawlen = cl + il;
    uint8_t *raw = malloc(rawlen), *pay = malloc(HDR + compressBound(rawlen));
    if (!raw || !pay) { free(raw); free(pay); g_msg = "Sin memoria para guardar"; return; }
    if (cl) memcpy(raw, c, cl);
    if (il) memcpy(raw + cl, ie, il);
    uLongf zl = compressBound(rawlen);
    compress2(pay + HDR, &zl, raw, rawlen, 9);
    put32(pay, MAGIC); put32(pay + 4, VERSION); put32(pay + 8, cl); put32(pay + 12, il); put32(pay + 16, crc);

    vmu_pkg_t pkg;
    static uint8_t icon[512];
    memset(&pkg, 0, sizeof pkg);
    snprintf(pkg.desc_short, sizeof pkg.desc_short, "WSDC partida");
    snprintf(pkg.desc_long, sizeof pkg.desc_long, "%.31s", g_title);
    snprintf(pkg.app_id, sizeof pkg.app_id, "WSDC");
    make_icon(&pkg, icon);
    pkg.eyecatch_type = VMUPKG_EC_NONE;
    pkg.data = pay;
    pkg.data_len = HDR + zl;
    job_t *j = malloc(sizeof *j);
    int ok = j && vmu_pkg_build(&pkg, &j->file, &j->flen) >= 0;
    printf("wsdc: guardar %s (%lu -> %lu bytes)\n", g_file, (unsigned long)rawlen, (unsigned long)zl);
    free(raw); free(pay);
    if (!ok) { free(j); g_msg = "No se pudo preparar la partida"; g_dirty = 1; return; }
    snprintf(j->path, sizeof j->path, "%s/%s", dir, g_file);
    j->crc = crc;
    g_busy = 1;
    g_thd = thd_create(0, writer, j);                     /* la escritura sigue en segundo plano */
    if (!g_thd) writer(j);
}

/* Automatico: 2 s sin escrituras (o 60 s seguidos escribiendo) y como mucho uno cada 20 s, porque escribir en la VMU
 * para la emulacion unas decimas y hay juegos que tocan su memoria de partida a menudo mientras se juega. */
static uint64_t g_first_dirty, g_last_save;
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
