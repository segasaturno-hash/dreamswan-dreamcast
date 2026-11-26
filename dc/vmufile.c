/* wsdc - ficheros en la VMU con la API vmufs de KOS (el fichero completo tal cual, cabecera VMS incluida).
 * Escribir en la VMU tarda ~1 s o mas (cada bloque de 512 bytes son varias transacciones Maple, mas la tabla de
 * bloques y el directorio): las escrituras van en un hilo con su propia copia, y el juego sigue. Una cada vez. */
#include <kos.h>
#include <dc/vmufs.h>
#include <dc/vmu_pkg.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "vmufile.h"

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

static maple_device_t *dev(void) { return maple_enum_type(0, MAPLE_FUNC_MEMCARD); }

int vmuf_present(void) { return dev() != NULL; }

int vmuf_free_blocks(void) {
    maple_device_t *d = dev();
    return d ? vmufs_free_blocks(d) : -1;
}

static vmu_dir_t *g_cdir;
static int g_cn, g_caching;
void vmuf_dir_cache(int on) {
    free(g_cdir); g_cdir = NULL; g_cn = 0;
    g_caching = on;
    if (on && dev() && vmufs_readdir(dev(), &g_cdir, &g_cn) < 0) { g_cdir = NULL; g_cn = 0; }
}

int vmuf_file_blocks(const char *fn) {
    maple_device_t *d = dev();
    vmu_dir_t *dir = NULL;
    int n = 0, blocks = 0;
    if (g_caching) { dir = g_cdir; n = g_cn; }
    else if (!d || vmufs_readdir(d, &dir, &n) < 0) return 0;
    size_t l = strlen(fn);
    for (int i = 0; i < n; i++) {
        if (!dir[i].filetype || strncmp(dir[i].filename, fn, l)) continue;
        int rest = 1;                                       /* el nombre en la VMU no lleva fin de cadena: relleno */
        for (size_t k = l; k < 12; k++) if (dir[i].filename[k] && dir[i].filename[k] != ' ') rest = 0;
        if (rest) { blocks = dir[i].filesize; break; }
    }
    if (!g_caching) free(dir);
    return blocks;
}

int vmuf_build(const char *desc_short, const char *desc_long, const uint8_t *pay, int len, uint8_t **file, int *flen) {
    static uint8_t icon[512];
    vmu_pkg_t pkg;
    memset(&pkg, 0, sizeof pkg);
    snprintf(pkg.desc_short, sizeof pkg.desc_short, "%.15s", desc_short);
    snprintf(pkg.desc_long, sizeof pkg.desc_long, "%.31s", desc_long);
    snprintf(pkg.app_id, sizeof pkg.app_id, "WSDC");
    pkg.icon_pal[0] = 0xF248; pkg.icon_pal[1] = 0xF8AF; pkg.icon_pal[2] = 0xFFFF; pkg.icon_pal[3] = 0xFFC4;
    for (int i = 4; i < 16; i++) pkg.icon_pal[i] = 0xF000;
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x += 2) {
            int a = icon_rows[y][x] == '.' ? 0 : icon_rows[y][x] - '0';
            int b = icon_rows[y][x + 1] == '.' ? 0 : icon_rows[y][x + 1] - '0';
            icon[y * 16 + x / 2] = (uint8_t)((a << 4) | b);
        }
    pkg.icon_cnt = 1;
    pkg.icon_data = icon;
    pkg.eyecatch_type = VMUPKG_EC_NONE;
    pkg.data = pay;
    pkg.data_len = len;
    return vmu_pkg_build(&pkg, file, flen) < 0 ? -1 : 0;
}

int vmuf_read_payload(const char *fn, uint8_t **pay, int *len) {
    maple_device_t *d = dev();
    void *buf = NULL;
    int size = 0;
    if (!d || vmufs_read(d, fn, &buf, &size) < 0 || !buf) return -1;
    vmu_pkg_t pkg;
    int r = -1;
    if (vmu_pkg_parse(buf, size, &pkg) >= 0 && pkg.data_len > 0) {
        *pay = malloc(pkg.data_len);
        if (*pay) { memcpy(*pay, pkg.data, pkg.data_len); *len = pkg.data_len; r = 0; }
    }
    free(buf);
    return r;
}

/* --- escritura en segundo plano --- */
typedef struct {
    maple_device_t *dev;
    char fn[13];
    uint8_t *file; int flen;
    void (*done)(int, void *); void *arg;
} job_t;
static kthread_t *g_thd;
static volatile int g_busy;

static void *writer(void *a) {
    job_t *j = a;
    uint64_t t0 = timer_ms_gettime64();
    int need = (j->flen + 511) / 512, avail = vmufs_free_blocks(j->dev) + vmuf_file_blocks(j->fn);
    int res = need > avail ? -1 : vmufs_write(j->dev, j->fn, j->file, j->flen, VMUFS_OVERWRITE) >= 0;
    printf("wsdc: VMU %s: %d bytes (%d bloques, hay %d) en %llu ms: %s\n", j->fn, j->flen, need, avail,
           (unsigned long long)(timer_ms_gettime64() - t0), res > 0 ? "ok" : res < 0 ? "no cabe" : "error");
    if (j->done) j->done(res, j->arg);
    free(j->file); free(j);
    g_busy = 0;
    return NULL;
}

int vmuf_write_async(const char *fn, uint8_t *file, int flen, void (*done)(int, void *), void *arg) {
    maple_device_t *d = dev();
    if (g_busy || !d) { free(file); return -1; }
    vmuf_wait();
    job_t *j = malloc(sizeof *j);
    if (!j) { free(file); return -1; }
    j->dev = d; snprintf(j->fn, sizeof j->fn, "%s", fn);
    j->file = file; j->flen = flen; j->done = done; j->arg = arg;
    g_busy = 1;
    g_thd = thd_create(0, writer, j);
    if (!g_thd) writer(j);
    return 0;
}

int vmuf_busy(void) { return g_busy; }
void vmuf_wait(void) { if (g_thd) { thd_join(g_thd, NULL); g_thd = NULL; } }
