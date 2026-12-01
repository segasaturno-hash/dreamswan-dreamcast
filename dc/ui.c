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
#include "splash.h"
#include "input.h"
#include "audio.h"
#include "state.h"
#include "vmufile.h"

/* Arranque: 240p, original x1 (pixeles exactos ocupando mas pantalla en una tele), sin contador de FPS, verticales en
 * antihorario (asi sale la imagen derecha), ingles, y preguntar antes de copiar partidas a la VMU. */
settings_t g_set = { VIEW_X1, 0, 0, 1, 1, 0, VMU_ASK };

/* ------------------------------------------------------------------ ajustes en la VMU */
#define CFG_FILE "WSDC_CFG"
#define CFG_MAGIC 0x46435357u      /* "WSCF" */
#define CFG_VERSION 1
void ui_settings_load(void) {
    uint8_t *pay = NULL; int len = 0;
    if (!vmuf_present() || vmuf_read_payload(CFG_FILE, &pay, &len) < 0) return;
    if (len >= 16 && (pay[0] | pay[1] << 8 | pay[2] << 16 | (uint32_t)pay[3] << 24) == CFG_MAGIC && pay[4] == CFG_VERSION) {
        const uint8_t *v = pay + 8;
        if (v[0] < VIEW_COUNT) g_set.view = v[0];
        g_set.show_fps = v[1] & 1; g_set.swap_ab = v[2] & 1; g_set.rot_ccw = v[3] & 1; g_set.lowres = v[4] & 1;
        g_set.lang = v[5] & 1;
        if (v[6] <= VMU_NEVER) g_set.vmu_save = v[6];
        printf("wsdc: ajustes leidos de la VMU\n");
    }
    free(pay);
}
static const char *settings_save(void) {
    if (!vmuf_present()) return TR("No VMU found", "No hay VMU");
    uint8_t pay[16] = { 'W', 'S', 'C', 'F', CFG_VERSION };
    uint8_t *v = pay + 8;
    v[0] = (uint8_t)g_set.view; v[1] = (uint8_t)g_set.show_fps; v[2] = (uint8_t)g_set.swap_ab; v[3] = (uint8_t)g_set.rot_ccw;
    v[4] = (uint8_t)g_set.lowres; v[5] = (uint8_t)g_set.lang; v[6] = (uint8_t)g_set.vmu_save;
    uint8_t *file; int flen;
    if (vmuf_build("WSDC settings", "wsdc - WonderSwan emulator", pay, sizeof pay, &file, &flen) < 0) return TR("Error", "Error");
    vmuf_wait();
    if (vmuf_write_async(CFG_FILE, file, flen, NULL, NULL) < 0) return TR("VMU busy, try again", "VMU ocupada, prueba otra vez");
    vmuf_wait();                                  /* 1 bloque: se espera, para poder decir si fue bien */
    return TR("Settings saved to the VMU (1 block)", "Ajustes guardados en la VMU (1 bloque)");
}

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
typedef struct { char name[256]; uint8_t dir; } entry_t;     /* nombre en UTF-8 (Rock Ridge hasta ~180 bytes, FAT hasta 255) */
static entry_t g_ent[MAXE];
static int g_nent;
static char g_cwd[320] = "";             /* "" = lista de unidades */

static int is_rom(const char *n) {
    char tmp[256];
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

/* Texto UTF-8: se cuenta y se corta por caracteres, nunca por bytes (los nombres pueden llevar acentos, etc.). */
static int u8len(const char *s) { int n = 0; for (; *s; s++) if (((unsigned char)*s & 0xC0) != 0x80) n++; return n; }
static const char *u8skip(const char *s, int n) {
    while (n > 0 && *s) { s++; while (((unsigned char)*s & 0xC0) == 0x80) s++; n--; }
    return s;
}
static void u8copy(char *dst, const char *s, int n) {
    while (n > 0 && *s) { *dst++ = *s++; while (((unsigned char)*s & 0xC0) == 0x80) *dst++ = *s++; n--; }
    *dst = 0;
}

/* Recorta a max caracteres con "..." (por la derecha, o por la izquierda si from_left). dst: al menos 4 * max + 4 bytes. */
static void fit(char *dst, const char *src, int max, int from_left) {
    int n = u8len(src);
    if (n <= max) { strcpy(dst, src); return; }
    if (from_left) { strcpy(dst, "..."); strcat(dst, u8skip(src, n - (max - 3))); }
    else { u8copy(dst, src, max - 3); strcat(dst, "..."); }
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
    char name[256] = "";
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
    char line[200], err[96] = "";
    int tick = 0, last_sel = -1;                       /* para desplazar el nombre largo de la fila elegida */
    for (;;) {
        input_read(&p);
        int k = input_nav(&p);
        if (k & K_UP) sel = sel > 0 ? sel - 1 : g_nent - 1;
        if (k & K_DOWN) sel = sel < g_nent - 1 ? sel + 1 : 0;
        if (k & K_LEFT) { sel -= rows; if (sel < 0) sel = 0; }
        if (k & K_RIGHT) { sel += rows; if (sel > g_nent - 1) sel = g_nent - 1; }
        if (k & K_Y) { ui_credits(bg); continue; }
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

        if (sel != last_sel) { tick = 0; last_sel = sel; }
        tick++;
        frame_open(bg);
        osd_text(48, 30, C_TITLE, TR("DreamSwan - WonderSwan for Dreamcast", "DreamSwan - WonderSwan para Dreamcast"));
        fit(line, g_cwd[0] ? g_cwd : TR("Drives", "Unidades"), 44, 1);
        osd_text(48, 64, C_GREY, line);
        if (g_nent <= (g_cwd[0] ? 1 : 0))
            osd_text(64, ly, C_GREY, g_cwd[0] ? TR("No ROMs (.ws / .wsc) in this folder", "No hay ROMs (.ws / .wsc) en esta carpeta")
                                              : TR("No drives found", "No hay ninguna unidad"));
        for (int i = 0; i < rows && top + i < g_nent; i++) {
            const entry_t *e = &g_ent[top + i];
            float y = ly + i * rowh;
            if (top + i == sel) osd_rect(40, y - 1, 600, y + rowh - 1, C_SEL);
            char nm[270];
            snprintf(nm, sizeof nm, "%s%s", e->name, e->dir && strcmp(e->name, "..") && g_cwd[0] ? "/" : "");
            int nc = u8len(nm);
            if (top + i == sel && nc > 44) {              /* nombre largo en la fila elegida: se desplaza, con pausa en los extremos */
                int span = nc - 44, o = (tick / 6) % (span + 41) - 20;     /* 20 pasos parado al principio y al final */
                if (o < 0) o = 0;
                if (o > span) o = span;
                u8copy(line, u8skip(nm, o), 44);
            } else fit(line, nm, 44, 0);
            osd_text(56, y + 1, e->dir ? C_DIR : C_TEXT, line);
        }
        if (g_nent > rows) {                          /* barra de desplazamiento */
            float h = rows * rowh, bh = h * rows / g_nent, by = ly + (h - bh) * top / (g_nent - rows);
            osd_rect(604, ly, 608, ly + h, 0x40FFFFFF);
            osd_rect(604, by, 608, by + bh, 0xC0FFFFFF);
        }
        if (err[0]) osd_text(48, 420, C_ERR, err);
        osd_text(48, 428, C_GREY, bg ? TR("A: open   B: back   Y: credits", "A: abrir   B: volver   Y: créditos")
                                     : TR("A: open   B: up   left/right: page   Y: credits", "A: abrir   B: subir   izq./der.: página   Y: créditos"));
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
        if (wait) osd_text_c(320, 262, C_GREY, TR("Press A", "Pulsa A"));
        frame_close();
    }
}

int ui_ask(const char *title, const char *msg, const char *msg2, const ws_t *bg) {
    pad_t p;
    ui_wait_release(bg);
    for (;;) {
        input_read(&p);
        int k = input_nav(&p);
        if (k & K_A) { ui_wait_release(bg); return 1; }
        if (k & K_B) { ui_wait_release(bg); return 0; }
        frame_open(bg);
        box(60, 160, 580, 320);
        osd_text_c(320, 176, C_TITLE, title);
        osd_text_c(320, 214, C_TEXT, msg);
        if (msg2) osd_text_c(320, 242, C_TEXT, msg2);
        osd_text_c(320, 284, C_DIR, TR("A: yes      B: no", "A: sí      B: no"));
        frame_close();
    }
}

void ui_loading(const char *name, int permil) {
    char line[160];
    frame_open(NULL);
    box(80, 170, 560, 300);
    osd_text_c(320, 186, C_TITLE, TR("Loading", "Cargando"));
    fit(line, name, 36, 1);
    osd_text_c(320, 220, C_TEXT, line);
    osd_rect(120, 258, 520, 274, 0xFF303848);
    osd_rect(120, 258, 120 + 400.0f * permil / 1000, 274, C_TITLE);
    frame_close();
}

/* ------------------------------------------------------------------ arranque y creditos */

void ui_splash(int ms) {
    pad_t p;
    splash_load();
    uint64_t t0 = timer_ms_gettime64();
    for (;;) {
        int t = (int)(timer_ms_gettime64() - t0);
        input_read(&p);
        int k = input_nav(&p);
        if (t >= ms || (t > 400 && (k & (K_A | K_B | K_START)))) break;
        float a = t < 500 ? t / 500.0f : t > ms - 500 ? (ms - t) / 500.0f : 1.0f;     /* fundido de entrada y de salida */
        frame_open(NULL);
        splash_draw(a);
        osd_frame();
        frame_close();
    }
    splash_free();
    ui_wait_release(NULL);
}

void ui_credits(const ws_t *bg) {
    pad_t p;
    ui_wait_release(bg);
    for (;;) {
        input_read(&p);
        if (input_nav(&p) & (K_A | K_B | K_START)) break;
        frame_open(bg);
        box(60, 90, 580, 390);
        osd_text_c(320, 106, C_TITLE, TR("Credits", "Créditos"));
        osd_text_c(320, 156, C_TEXT, "DreamSwan");
        osd_text_c(320, 188, C_GREY, TR("WonderSwan / WonderSwan Color emulator", "Emulador de WonderSwan / WonderSwan Color"));
        osd_text_c(320, 212, C_GREY, TR("for Sega Dreamcast", "para Sega Dreamcast"));
        osd_text_c(320, 274, C_DIR, TR("Author: Alfonso M. González \"Ryo Suzuki\"", "Autor: Alfonso M. González \"Ryo Suzuki\""));
        osd_text_c(320, 306, C_TEXT, "www.segasaturno.com");
        osd_text_c(320, 356, C_GREY, TR("Press A", "Pulsa A"));
        frame_close();
    }
    ui_wait_release(bg);
}

/* ------------------------------------------------------------------ menu de pausa */

static const char *view_name(int v) {
    switch (v) {
    case VIEW_FIT: return TR("Fit", "Ajustada");
    case VIEW_X1: return "Original x1";
    case VIEW_X2: return "Original x2";
    case VIEW_FULL: return TR("Full screen", "Completa");
    default: return TR("TV safe (CRT)", "Segura TV (CRT)");
    }
}

/* 480 <-> 240p. La PVR se reinicia (gpu_set_video) y la fuente vuelve a la VRAM (osd_init). En 240p x2 no cabe. */
void ui_set_video(int lowres) {
    g_set.lowres = lowres;
    gpu_set_video(lowres);
    osd_init();
    if (lowres && g_set.view == VIEW_X2) { g_set.view = VIEW_X1; gpu_set_view(g_set.view); }
}

int ui_state_slot;                       /* ranura elegida para guardar/cargar estado (0..STATE_SLOTS-1) */

/* Opciones. Los cambios valen al momento; "Guardar ajustes" los deja en la VMU para el proximo arranque. */
static void ui_options(const ws_t *ws, int vertical) {
    enum { O_VIDEO, O_VIEW, O_FPS, O_SWAP, O_ROT, O_VMU, O_LANG, O_SAVE, O_BACK, O_N };
    int sel = 0;
    const char *note = NULL;
    pad_t p;
    ui_wait_release(ws);
    for (;;) {
        input_read(&p);
        int k = input_nav(&p);
        if (k & K_UP) { sel = (sel + O_N - 1) % O_N; note = NULL; }
        if (k & K_DOWN) { sel = (sel + 1) % O_N; note = NULL; }
        int d = (k & K_RIGHT) ? 1 : (k & K_LEFT) ? -1 : (k & K_A) ? 1 : 0;
        if (d) {
            switch (sel) {
            case O_VIDEO: ui_set_video(!g_set.lowres); break;
            case O_VIEW:
                do g_set.view = (g_set.view + VIEW_COUNT + d) % VIEW_COUNT;
                while (g_set.lowres && g_set.view == VIEW_X2);           /* en 240p x2 no cabe */
                gpu_set_view(g_set.view);
                break;
            case O_FPS: g_set.show_fps ^= 1; break;
            case O_SWAP: g_set.swap_ab ^= 1; break;
            case O_ROT:
                g_set.rot_ccw ^= 1;
                if (vertical) gpu_set_rotation(g_set.rot_ccw ? GPU_ROT_CCW : GPU_ROT_CW);
                break;
            case O_VMU: g_set.vmu_save = (g_set.vmu_save + 3 + d) % 3; break;
            case O_LANG: g_set.lang ^= 1; break;
            default: break;
            }
        }
        if (k & (K_A | K_START)) {
            if (sel == O_SAVE) note = settings_save();
            if (sel == O_BACK) break;
        }
        if (k & K_B) break;

        const char *label[O_N] = { TR("Video mode", "Modo de vídeo"), TR("Screen", "Pantalla"), TR("Show FPS", "Mostrar FPS"),
                                   TR("Swap A/B", "Intercambiar A/B"), TR("Rotation", "Giro"),
                                   TR("Game saves to VMU", "Partidas en la VMU"), TR("Language", "Idioma"),
                                   TR("Save settings to VMU", "Guardar ajustes en la VMU"), TR("Back", "Volver") };
        frame_open(ws);
        box(70, 52, 570, 456);
        osd_text_c(320, 62, C_TITLE, TR("Options", "Opciones"));
        for (int i = 0; i < O_N; i++) {
            float y = 100 + i * 28;
            if (i == sel) osd_rect(82, y - 2, 558, y + 25, C_SEL);
            osd_text(94, y, (i == O_ROT && !vertical) ? C_GREY : C_TEXT, label[i]);
            const char *v = NULL;
            switch (i) {
            case O_VIDEO: v = g_set.lowres ? "240p" : "480"; break;
            case O_VIEW: v = view_name(g_set.view); break;
            case O_FPS: v = g_set.show_fps ? TR("Yes", "Sí") : "No"; break;
            case O_SWAP: v = g_set.swap_ab ? TR("Yes", "Sí") : "No"; break;
            case O_ROT: v = g_set.rot_ccw ? TR("Anticlockwise", "Antihorario") : TR("Clockwise", "Horario"); break;
            case O_VMU: v = g_set.vmu_save == VMU_ASK ? TR("Ask", "Preguntar") : g_set.vmu_save == VMU_ALWAYS ? TR("Always", "Siempre")
                                                                                                           : TR("Never", "Nunca"); break;
            case O_LANG: v = g_set.lang ? "Español" : "English"; break;
            default: break;
            }
            if (v) { char b[40]; snprintf(b, sizeof b, "< %s >", v); osd_text(546 - osd_text_w(b), y, i == sel ? C_DIR : C_GREY, b); }
        }
        const char *help = note;
        if (!help) switch (sel) {
            case O_VIEW: help = g_set.view == VIEW_SAFE ? TR("Margins for CRT TVs (overscan)", "Márgenes para teles de tubo (overscan)")
                              : g_set.view == VIEW_FIT || g_set.view == VIEW_FULL ? TR("Fills the screen: VGA, flat TVs", "Llena la pantalla: VGA, teles planas")
                              : TR("Exact pixels", "Píxeles exactos"); break;
            case O_VMU: help = g_set.vmu_save == VMU_ASK ? TR("Asks before the first copy of each game", "Pregunta antes de la primera copia de cada juego")
                             : g_set.vmu_save == VMU_ALWAYS ? TR("Copies every game save automatically", "Copia todas las partidas sin preguntar")
                             : TR("Game saves stay only until power off", "Las partidas se pierden al apagar"); break;
            case O_SAVE: help = TR("Remembers these options (1 block)", "Recuerda estas opciones (1 bloque)"); break;
            default: break;
            }
        if (help) osd_text_c(320, 362, note ? C_DIR : C_GREY, help);
        osd_text_c(320, 422, C_GREY, TR("A: change   left/right: change   B: back", "A: cambiar   izq./der.: cambiar   B: volver"));
        frame_close();
    }
    ui_wait_release(ws);
}

int ui_pause(const ws_t *ws, int vertical) {
    enum { I_CONT, I_SSAVE, I_SLOAD, I_GSAVE, I_OPT, I_RESET, I_ROM, I_CREDITS, I_EXIT, I_N };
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
        if ((sel == I_SSAVE || sel == I_SLOAD) && (k & (K_LEFT | K_RIGHT))) {
            ui_state_slot = (ui_state_slot + STATE_SLOTS + ((k & K_RIGHT) ? 1 : -1)) % STATE_SLOTS;
            confirm = 0;
        }
        if (k & (K_A | K_START)) {
            if (sel == I_CONT) break;
            if (sel == I_SSAVE) {
                if (state_used(ui_state_slot) && !confirm) confirm = 1;          /* ocupada: pedir otra pulsacion */
                else { ui_wait_release(ws); return PM_STATE_SAVE; }
            }
            if (sel == I_SLOAD && state_used(ui_state_slot)) { ui_wait_release(ws); return PM_STATE_LOAD; }
            if (sel == I_GSAVE) { ui_wait_release(ws); return PM_GAME_SAVE; }
            if (sel == I_OPT) { ui_options(ws, vertical); continue; }
            if (sel == I_RESET) { ui_wait_release(ws); return PM_RESET; }
            if (sel == I_ROM) { ui_wait_release(ws); return PM_BROWSER; }
            if (sel == I_CREDITS) { ui_credits(ws); continue; }
            if (sel == I_EXIT) return PM_EXIT;
        }
        if (k & K_B) break;

        const char *label[I_N] = { TR("Continue", "Continuar"), TR("Save state", "Guardar estado"), TR("Load state", "Cargar estado"),
                                   TR("Copy game save to VMU", "Copiar partida a la VMU"), TR("Options", "Opciones"),
                                   TR("Reset game", "Reiniciar juego"), TR("Load another ROM", "Cargar otra ROM"),
                                   TR("Credits", "Créditos"), TR("Exit to console menu", "Salir al menú de la consola") };
        frame_open(ws);
        box(110, 52, 530, 456);
        osd_text_c(320, 62, C_TITLE, TR("Pause", "Pausa"));
        for (int i = 0; i < I_N; i++) {
            float y = 100 + i * 30;
            if (i == sel) osd_rect(122, y - 2, 518, y + 25, C_SEL);
            uint32_t col = (i == I_SLOAD && !state_used(ui_state_slot)) ? C_GREY : C_TEXT;
            osd_text(134, y, col, label[i]);
            if (i == I_SSAVE || i == I_SLOAD) {
                char b[40]; snprintf(b, sizeof b, TR("< Slot %d >", "< Ranura %d >"), ui_state_slot + 1);
                osd_text(506 - osd_text_w(b), y, i == sel ? C_DIR : C_GREY, b);
            }
        }
        if (sel == I_SSAVE || sel == I_SLOAD) {                 /* que hay en la ranura */
            char info[80];
            if (confirm) snprintf(info, sizeof info, TR("Slot %d in use: A again to overwrite", "Ranura %d ocupada: A otra vez para sobrescribir"), ui_state_slot + 1);
            else state_desc(ui_state_slot, info, sizeof info);
            osd_text_c(320, 388, confirm ? C_ERR : C_DIR, info);
        }
        osd_text_c(320, 422, C_GREY, TR("A: select   left/right: slot   B: back", "A: elegir   izq./der.: ranura   B: volver"));
        frame_close();
    }
    ui_wait_release(ws);
    return PM_CONTINUE;
}
