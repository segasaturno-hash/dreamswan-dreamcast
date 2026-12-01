/* wsdc - menus: explorador de ROMs, menu de pausa y mensajes. */
#ifndef WSDC_UI_H
#define WSDC_UI_H
#include <stddef.h>
#include "../core/ws.h"

enum { VMU_ASK, VMU_ALWAYS, VMU_NEVER };     /* partidas del cartucho en la VMU */

typedef struct {
    int view;        /* VIEW_* (proj.h) */
    int show_fps;
    int swap_ab;
    int rot_ccw;     /* juegos verticales: 1 = antihorario (imagen derecha, por defecto), 0 = horario (cabeza abajo) */
    int lowres;      /* 0 = 640x480, 1 = 320x240 (240p en RGB/compuesto) */
    int lang;        /* 0 = ingles (por defecto), 1 = espanol */
    int vmu_save;    /* VMU_ASK (por defecto): la primera vez que un juego guarda se pregunta si copiarlo a la VMU */
} settings_t;
extern settings_t g_set;

/* Texto en el idioma elegido: TR("Load", "Cargar"). */
#define TR(en, es) (g_set.lang ? (es) : (en))

/* Ajustes en la VMU (fichero WSDC_CFG, 1 bloque): se leen al arrancar y solo se escriben si el usuario lo pide. */
void ui_settings_load(void);

/* Pantalla de arranque DreamSwan durante ms milisegundos (con fundido; A/B/START la saltan). */
void ui_splash(int ms);
/* Creditos. bg = juego en pausa para el fondo (o NULL). */
void ui_credits(const ws_t *bg);

/* Cambia el modo de video (reinicia la PVR y la fuente). */
void ui_set_video(int lowres);

/* Elige una ROM. bg = juego en pausa para el fondo (o NULL). Devuelve 1 con la ruta en path, 0 si se cancela
 * (B en la lista de unidades, solo si hay juego cargado). */
int ui_browser(char *path, size_t n, const ws_t *bg);
/* Disco con una sola ROM en la raiz (sin carpetas): devuelve 1 y su ruta, para arrancarla sin explorador. */
int ui_single_rom(char *path, size_t n);

enum { PM_CONTINUE, PM_RESET, PM_BROWSER, PM_EXIT, PM_STATE_SAVE, PM_STATE_LOAD, PM_GAME_SAVE };
extern int ui_state_slot;                /* ranura de estado elegida en el menu (para PM_STATE_*) */
int ui_pause(const ws_t *ws, int vertical);

/* Mensaje en una caja. wait = esperar A/START/B. bg como arriba. */
void ui_message(const char *title, const char *msg, int wait, const ws_t *bg);
/* Pregunta si/no (A = si, B = no). */
int ui_ask(const char *title, const char *msg, const char *msg2, const ws_t *bg);
/* Pantalla de carga con barra (0..1000). */
void ui_loading(const char *name, int permil);

/* Espera a que se suelten todos los botones (para que el boton que cierra un menu no llegue al juego). */
void ui_wait_release(const ws_t *bg);
#endif
