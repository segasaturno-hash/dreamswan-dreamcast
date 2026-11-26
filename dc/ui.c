/* wsdc - menus sobre la lista TR (dc/osd.c). Cada pantalla es un bucle a 60 Hz que tambien atiende al audio. */
#include <kos.h>
#include <dirent.h>
#include <string.h>
#include <strings.h>
#include <stdio.h>
#include <stdlib.h>
#include "ui.h"
#include "gpu.h"
#include "osd.h"
#include "input.h"
#include "audio.h"
#include "state.h"

/* Arranque: 240p, original x1 (pixeles exactos ocupando mas pantalla en una tele), sin contador de FPS */
settings_t g_set = { VIEW_X1, 0, 0, 1, 1 };   /* verticales en antihorario: asi sale la imagen derecha */

/* colores ARGB */
#define C_BG      0xFF141C2Cu
#define C_DIM     0xC0000000u
#define C_TITLE   0xFF7FD4FFu
#define C_TEXT    0xFFE8E8E8u
#define C_GREY    0xFF8890A0u
#define C_DIR     0xFFFFD27Fu
#define C_SEL     0xA0305890u
#define C_BOX     0xE0182030u
#define C_ERR     0xFFFF8080u

static void frame_open(const ws_t *bg) {
    gpu_frame_begin();
    if (bg) gpu_frame_game(bg);
    gpu_frame_tr();
    osd_frame();
    osd_rect(0, 0, 640, 480, bg ? C_DIM : C_BG);
}

static void frame_close(void) {
    gpu_frame_end();
    audio_poll();
}

static void box(float x0, float y0, float x1, float y1) {
    osd_rect(x0, y0, x1, y1, C_BOX);
    osd_rect(x0, y0, x1, y0 + 2, C_TITLE);
}

void ui_wait_release(const ws_t *bg) {
    pad_t p;
    for (int i = 0; i < 120; i++) {               /* como mucho 2 s */
        input_read(&p);
        if (!p.present || (!p.held && p.ltrig < 64 && p.rtrig < 64)) break;
        frame_open(bg); frame_close();
    }
    input_nav(&p);                                /* el flanco de la proxima pulsacion empieza de cero */
}

/* ------------------------------------------------------------------ explorador */

#define MAXE 512
typedef struct { char name[200]; uint8_t dir; } entry_t;
static entry_t g_ent[MAXE];
static int g_nent;
static char g_cwd[256] = "";             /* "" = lista de unidades */

static int is_rom(const char *n) {
    char tmp[200];
    strncpy(tmp, n, sizeof tmp - 1); tmp[sizeof tmp - 1] = 0;
    char *semi = strchr(tmp, ';');       /* ISO9660 sin extensiones: "JUEGO.WS;1" */
    if (semi) *semi = 0;
    const char *e = strrchr(tmp, '.');
    return e && (!strcasecmp(e, ".ws") || !strcasecmp(e, ".wsc"));
}

static int cmp_ent(const void *a, const void *b) {
    const entry_t *x = a, *y = b;
    if (x->dir != y->dir) return y->dir - x->dir;
    return strcasecmp(x->name, y->name);
}

static int dir_exists(const char *p) {
    DIR *d = opendir(p);
    if (!d) return 0;
    closedir(d);
    return 1;
}

static void scan(void) {
    g_nent = 0;
    if (!g_cwd[0]) {
        static const char *dev[] = { "/cd", "/rd", "/pc", "/sd" };
        for (unsigned i = 0; i < sizeof dev / sizeof dev[0]; i++)
            if (dir_exists(dev[i])) { strcpy(g_ent[g_nent].name, dev[i]); g_ent[g_nent].dir = 1; g_nent++; }
        return;
    }
    strcpy(g_ent[0].name, ".."); g_ent[0].dir = 1; g_nent = 1;
    DIR *d = opendir(g_cwd);
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d)) && g_nent < MAXE) {
        if (de->d_name[0] == '.') continue;
        int isdir = de->d_type == DT_DIR;
        if (!isdir && !is_rom(de->d_name)) continue;
        strncpy(g_ent[g_nent].name, de->d_name, sizeof g_ent[0].name - 1);
        g_ent[g_nent].name[sizeof g_ent[0].name - 1] = 0;
        g_ent[g_nent].dir = (uint8_t)isdir;
        g_nent++;
    }
    closedir(d);
    qsort(g_ent + 1, g_nent - 1, sizeof g_ent[0], cmp_ent);
}

static void go_up(void) {
    char *s = strrchr(g_cwd, '/');
    if (!s || s == g_cwd) g_cwd[0] = 0;       /* "/cd" -> unidades */
    else *s = 0;
}

/* Recorta por la derecha a max caracteres (UTF-8 basta con bytes: los nombres de ROM suelen ser ASCII). */
static void fit(char *dst, const char *src, int max, int from_left) {
    int n = (int)strlen(src);
    if (n <= max) { strcpy(dst, src); return; }
    if (from_left) { strcpy(dst, "..."); strcat(dst, src + n - (max - 3)); }
    else { memcpy(dst, src, max - 3); strcpy(dst + max - 3, "..."); }
}

/* Primera vez: empezar en la unidad que tenga ROMs (disco, si no el romdisk). */
static void pick_start(void) {
    static const char *dev[] = { "/cd", "/rd", "/pc" };
    for (unsigned i = 0; i < sizeof dev / sizeof dev[0]; i++) {
        strcpy(g_cwd, dev[i]);
        scan();
        if (g_nent > 1) return;
    }
    g_cwd[0] = 0;
}

/* Disco de un solo juego: si en la raiz de /cd hay exactamente una ROM (y ninguna carpeta), su ruta. */
int ui_single_rom(char *path, size_t n) {
    DIR *d = opendir("/cd");
    if (!d) return 0;
    struct dirent *de;
    int roms = 0, dirs = 0;
    char name[200] = "";
    while ((de = readdir(d))) {
        if (de->d_name[0] == '.') continue;
        if (de->d_type == DT_DIR) { dirs++; continue; }
        if (is_rom(de->d_name)) { roms++; strncpy(name, de->d_name, sizeof name - 1); }
    }
    closedir(d);
    if (roms != 1 || dirs) return 0;
    snprintf(path, n, "/cd/%s", name);
    return 1;
}

int ui_browser(char *path, size_t n, const ws_t *bg) {
    static int started, sel, top;
    if (!started) { pick_start(); started = 1; sel = (g_cwd[0] && g_nent > 1) ? 1 : 0; }
    scan();
    if (sel >= g_nent) sel = 0;
    const int rows = 12, rowh = 26, ly = 104;
    pad_t p;
    char line[64], err[96] = "";
    for (;;) {
        input_read(&p);
        int k = input_nav(&p);
        if (k & K_UP) sel = sel > 0 ? sel - 1 : g_nent - 1;
        if (k & K_DOWN) sel = sel < g_nent - 1 ? sel + 1 : 0;
        if (k & K_LEFT) { sel -= rows; if (sel < 0) sel = 0; }
        if (k & K_RIGHT) { sel += rows; if (sel > g_nent - 1) sel = g_nent - 1; }
        if (k & K_B) {
            if (!g_cwd[0]) { if (bg) return 0; }
            else { go_up(); scan(); sel = 0; top = 0; err[0] = 0; }
        }
        if ((k & (K_A | K_START)) && g_nent > 0) {
            entry_t *e = &g_ent[sel];
            err[0] = 0;
            if (e->dir) {
                if (!strcmp(e->name, "..")) go_up();
                else if (!g_cwd[0]) strcpy(g_cwd, e->name);
                else if (strlen(g_cwd) + strlen(e->name) + 2 < sizeof g_cwd) { strcat(g_cwd, "/"); strcat(g_cwd, e->name); }
                scan(); top = 0;
                sel = (g_cwd[0] && g_nent > 1) ? 1 : 0;   /* primera entrada real, no ".." */
            } else {
                snprintf(path, n, "%s/%s", g_cwd, e->name);
                return 1;
            }
        }
        if (sel < top) top = sel;
        if (sel >= top + rows) top = sel - rows + 1;

        frame_open(bg);
        osd_text(48, 30, C_TITLE, "wsdc - WonderSwan para Dreamcast");
        fit(line, g_cwd[0] ? g_cwd : "Unidades", 44, 1);
        osd_text(48, 64, C_GREY, line);
        if (g_nent <= (g_cwd[0] ? 1 : 0))
            osd_text(64, ly, C_GREY, g_cwd[0] ? "No hay ROMs (.ws / .wsc) en esta carpeta" : "No hay ninguna unidad");
        for (int i = 0; i < rows && top + i < g_nent; i++) {
            const entry_t *e = &g_ent[top + i];
            float y = ly + i * rowh;
            if (top + i == sel) osd_rect(40, y - 1, 600, y + rowh - 1, C_SEL);
            char nm[210];
            snprintf(nm, sizeof nm, "%s%s", e->name, e->dir && strcmp(e->name, "..") && g_cwd[0] ? "/" : "");
            fit(line, nm, 44, 0);
            osd_text(56, y + 1, e->dir ? C_DIR : C_TEXT, line);
        }
        if (g_nent > rows) {                          /* barra de desplazamiento */
            float h = rows * rowh, bh = h * rows / g_nent, by = ly + (h - bh) * top / (g_nent - rows);
            osd_rect(604, ly, 608, ly + h, 0x40FFFFFF);
            osd_rect(604, by, 608, by + bh, 0xC0FFFFFF);
        }
        if (err[0]) osd_text(48, 420, C_ERR, err);
        osd_text(48, 428, C_GREY, bg ? "A: abrir   B: volver   L/R+START en juego: menu" : "A: abrir   B: subir   izq./der.: pagina");
        frame_close();
    }
}

/* ------------------------------------------------------------------ mensajes y carga */

void ui_message(const char *title, const char *msg, int wait, const ws_t *bg) {
    pad_t p;
    int frames = wait ? 1 << 30 : 1;
    for (int i = 0; i < frames; i++) {
        if (wait) {
            input_read(&p);
            if (input_nav(&p) & (K_A | K_B | K_START)) break;
        }
        frame_open(bg);
        box(80, 170, 560, 300);
        osd_text_c(320, 186, C_TITLE, title);
        osd_text_c(320, 222, C_TEXT, msg);
        if (wait) osd_text_c(320, 262, C_GREY, "Pulsa A");
        frame_close();
    }
}

void ui_loading(const char *name, int permil) {
    char line[64];
    frame_open(NULL);
    box(80, 170, 560, 300);
    osd_text_c(320, 186, C_TITLE, "Cargando");
    fit(line, name, 36, 1);
    osd_text_c(320, 220, C_TEXT, line);
    osd_rect(120, 258, 520, 274, 0xFF303848);
    osd_rect(120, 258, 120 + 400.0f * permil / 1000, 274, C_TITLE);
    frame_close();
}

/* ------------------------------------------------------------------ menu de pausa */

static const char *view_name[VIEW_COUNT] = { "Ajustada", "Original x1", "Original x2", "Completa" };

/* 480 <-> 240p. La PVR se reinicia (gpu_set_video) y la fuente vuelve a la VRAM (osd_init). En 240p x2 no cabe. */
void ui_set_video(int lowres) {
    g_set.lowres = lowres;
    gpu_set_video(lowres);
    osd_init();
    if (lowres && g_set.view == VIEW_X2) { g_set.view = VIEW_X1; gpu_set_view(g_set.view); }
}

int ui_state_slot;                       /* ranura elegida para guardar/cargar estado (0..STATE_SLOTS-1) */

int ui_pause(const ws_t *ws, int vertical) {
    enum { I_CONT, I_SSAVE, I_SLOAD, I_VIDEO, I_VIEW, I_FPS, I_SWAP, I_ROT, I_RESET, I_ROM, I_EXIT, I_N };
    static const char *label[I_N] = { "Continuar", "Guardar estado", "Cargar estado", "Modo de vídeo", "Pantalla",
                                      "Mostrar FPS", "Intercambiar A/B", "Giro (vertical)", "Reiniciar juego",
                                      "Cargar otra ROM", "Salir al menu de la consola" };
    static int sel;                          /* se recuerda: guardar/cargar seguidos sin bajar cada vez */
    int confirm = 0;                         /* 1 = la proxima A sobrescribe la ranura ocupada */
    pad_t p;
    ui_wait_release(ws);
    state_scan();                            /* que ranuras hay ya en la VMU */
    for (;;) {
        input_read(&p);
        int k = input_nav(&p);
        if (k & K_UP) { sel = (sel + I_N - 1) % I_N; confirm = 0; }
        if (k & K_DOWN) { sel = (sel + 1) % I_N; confirm = 0; }
        int d = (k & K_RIGHT) ? 1 : (k & K_LEFT) ? -1 : (k & K_A) ? 1 : 0;
        if ((sel == I_SSAVE || sel == I_SLOAD) && (k & (K_LEFT | K_RIGHT))) {
            ui_state_slot = (ui_state_slot + STATE_SLOTS + ((k & K_RIGHT) ? 1 : -1)) % STATE_SLOTS;
            confirm = 0;
            d = 0;
        }
        if (sel == I_SSAVE || sel == I_SLOAD) d = 0;    /* A en estas dos ejecuta (abajo), no cambia valor */
        if (d) {
            switch (sel) {
            case I_VIDEO:
                ui_set_video(!g_set.lowres);
                break;
            case I_VIEW:
                do g_set.view = (g_set.view + VIEW_COUNT + d) % VIEW_COUNT;
                while (g_set.lowres && g_set.view == VIEW_X2);           /* en 240p x2 no cabe */
                gpu_set_view(g_set.view);
                break;
            case I_FPS: g_set.show_fps ^= 1; break;
            case I_SWAP: g_set.swap_ab ^= 1; break;
            case I_ROT:
                g_set.rot_ccw ^= 1;
                if (vertical) gpu_set_rotation(g_set.rot_ccw ? GPU_ROT_CCW : GPU_ROT_CW);
                break;
            default: break;
            }
        }
        if (k & (K_A | K_START)) {
            if (sel == I_CONT) break;
            if (sel == I_SSAVE) {
                if (state_used(ui_state_slot) && !confirm) confirm = 1;          /* ocupada: pedir otra pulsacion */
                else { ui_wait_release(ws); return PM_STATE_SAVE; }
            }
            if (sel == I_SLOAD && state_used(ui_state_slot)) { ui_wait_release(ws); return PM_STATE_LOAD; }
            if (sel == I_RESET) { ui_wait_release(ws); return PM_RESET; }
            if (sel == I_ROM) { ui_wait_release(ws); return PM_BROWSER; }
            if (sel == I_EXIT) return PM_EXIT;
        }
        if (k & K_B) break;

        frame_open(ws);
        box(110, 52, 530, 456);
        osd_text_c(320, 62, C_TITLE, "Pausa");
        for (int i = 0; i < I_N; i++) {
            float y = 96 + i * 26;
            if (i == sel) osd_rect(122, y - 2, 518, y + 25, C_SEL);
            uint32_t col = (i == I_ROT && !vertical) || (i == I_SLOAD && !state_used(ui_state_slot)) ? C_GREY : C_TEXT;
            osd_text(134, y, col, label[i]);
            const char *v = NULL;
            char slotv[24];
            switch (i) {
            case I_SSAVE: case I_SLOAD: snprintf(slotv, sizeof slotv, "Ranura %d", ui_state_slot + 1); v = slotv; break;
            case I_VIDEO: v = g_set.lowres ? "240p" : "480"; break;
            case I_VIEW: v = view_name[g_set.view]; break;
            case I_FPS: v = g_set.show_fps ? "Sí" : "No"; break;
            case I_SWAP: v = g_set.swap_ab ? "Sí" : "No"; break;
            case I_ROT: v = g_set.rot_ccw ? "Antihorario" : "Horario"; break;
            default: break;
            }
            if (v) { char b[40]; snprintf(b, sizeof b, "< %s >", v); osd_text(506 - osd_text_w(b), y, i == sel ? C_DIR : C_GREY, b); }
        }
        if (sel == I_SSAVE || sel == I_SLOAD) {                 /* que hay en la ranura */
            char info[80];
            if (confirm) snprintf(info, sizeof info, "Ranura %d ocupada: A otra vez para sobrescribir", ui_state_slot + 1);
            else state_desc(ui_state_slot, info, sizeof info);
            osd_text_c(320, 390, confirm ? C_ERR : C_DIR, info);
        }
        osd_text_c(320, 422, C_GREY, "A: elegir   izq./der.: cambiar   B: volver");
        frame_close();
    }
    ui_wait_release(ws);
    return PM_CONTINUE;
}
