import sys
p = sys.argv[1]
s = open(p, encoding='utf-8').read()
def rep(old, new, n=1):
    global s
    assert s.count(old) == n, (old[:70], s.count(old))
    s = s.replace(old, new)

rep('#include "ui.h"\n', '#include "ui.h"\n#include "save.h"\n')
# antes de soltar el nucleo anterior: guardar su partida
rep("""    if (g_ws) { ws_destroy(g_ws); g_ws = NULL; }
    uint8_t *buf = memalign""", """    if (g_ws) { save_detach(); ws_destroy(g_ws); g_ws = NULL; }
    uint8_t *buf = memalign""")
# tras cargar la ROM: identificar el juego y leer su partida de la VMU
rep("""    ws_set_scene_mode(g_ws, 1);
    ws_set_scene_band_limit(g_ws, 64);   /* parallax por lineas: ~47 bandas en Makaimura; con 32 caia a software */
    gpu_reset();""", """    {   /* partida en la VMU: el juego se identifica por el CRC32 de la ROM; titulo = nombre sin etiquetas */
        char title[64];
        snprintf(title, sizeof title, "%s", nm);
        char *cut = strpbrk(title, "([.");
        if (cut) *cut = 0;
        for (int i = (int)strlen(title) - 1; i >= 0 && title[i] == ' '; i--) title[i] = 0;
        save_attach(g_ws, dst, (size_t)n, title);
        save_load();
    }
    ws_set_scene_mode(g_ws, 1);
    ws_set_scene_band_limit(g_ws, 64);   /* parallax por lineas: ~47 bandas en Makaimura; con 32 caia a software */
    gpu_reset();""")
# avisos en pantalla
rep("""static uint64_t g_hint_until;          /* aviso "manten START" al empezar un juego */

static void draw_osd(void) {""", """static uint64_t g_hint_until;          /* aviso "manten START" al empezar un juego */
static const char *g_msg;              /* aviso de la VMU (cargada, guardada, error) */
static uint64_t g_msg_until;

static void msg_check(void) {
    const char *m = save_take_message();
    if (m) { g_msg = m; g_msg_until = timer_us_gettime64() + 3000000; }
}

static void draw_osd(void) {
    if (g_msg && timer_us_gettime64() < g_msg_until) {
        int w = osd_text_w(g_msg);
        osd_rect(320 - w / 2 - 10, 40, 320 + w / 2 + 10, 40 + OSD_CH + 6, 0xC0000000);
        osd_text_c(320, 43, 0xFFFFE070, g_msg);
    }""")
# guardado automatico cada vuelta del bucle; y al abrir el menu
rep("""        if (input_menu_combo(&pad) || long_start) {
            st_frames = 0; st_tap = 0; g_hint_until = 0;""", """        save_poll();
        msg_check();
        if (input_menu_combo(&pad) || long_start) {
            st_frames = 0; st_tap = 0; g_hint_until = 0;
            save_flush();                              /* al abrir el menu la partida queda en la VMU */
            msg_check();""")
rep("""    g_hint_until = timer_us_gettime64() + 5000000;""", """    g_hint_until = timer_us_gettime64() + 5000000;
    msg_check();                         /* "Partida cargada de la VMU" / "No hay VMU" */""")
# salir: guardar
rep("""    audio_shutdown();
    ws_destroy(g_ws);""", """    if (g_ws) save_detach();
    audio_shutdown();
    ws_destroy(g_ws);""")
open(p, 'w', encoding='utf-8').write(s)
print("ok")
