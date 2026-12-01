/* wsdc - mando.
 * HORIZONTAL (cruceta = grupo X de la WonderSwan):
 *   cruceta -> X1..X4 (arriba, derecha, abajo, izquierda)   stick -> Y1..Y4   L + cruceta -> Y1..Y4
 *   A -> A, B -> B, X -> B, Y -> A (las dos manos posibles; "Intercambiar A/B" en el menu)   START -> START
 * VERTICAL (la consola se sujeta girada; la cruceta hace de grupo Y y los botones frontales de grupo X):
 *   cruceta -> Y1..Y4 girado con la pantalla   stick y botones frontales (Y arriba, B derecha, A abajo, X izq.) -> X1..X4
 *   L -> B, R -> A, START -> START
 *   La imagen derecha es la girada en sentido ANTIHORARIO (u = y, v = 224 - x; comprobado con capturas de Beat Mania y
 *   Digimon WSC): ahi el "arriba" de la pantalla es la derecha de la WonderSwan (Y2), la derecha es Y3, abajo Y4 e
 *   izquierda Y1 (comprobado en el menu de Beat Mania: Y4 baja el cursor). En horario, al reves (arriba = Y4).
 * L + R + START abre el menu (en vertical L y R son B y A, pero los tres a la vez no se usan jugando). */
#include <kos.h>
#include <string.h>
#include "input.h"
#include "../core/ws.h"
#include "proj.h"

#ifdef WSDC_AUTOTEST
/* Prueba automatica en Flycast (sin nadie al mando): botones por tiempo desde el arranque. */
static void autotest(pad_t *p) {
    uint32_t t = (uint32_t)timer_ms_gettime64();
#ifdef WSDC_REPLAY
#ifdef WSDC_SHOTPAUSE
    if (t >= 40000 && t < 40300) { p->held |= CONT_START; p->ltrig = 255; p->rtrig = 255; return; }   /* capturas: menu de pausa a los 40 s */
#endif
    if (t > 8000) return;              /* con repeticion por frames solo se automatiza el explorador */
#endif
    static const struct { uint32_t t0, t1, b; int lt, rt; } s[] = {
        { 6000, 6100, CONT_A, 0, 0 },                  /* explorador: abrir lo seleccionado (la primera ROM o carpeta) */
#ifdef WSDC_PICK2
        { 6400, 6500, CONT_DPAD_DOWN, 0, 0 },          /* GDI con carpeta: bajar a la segunda ROM y abrirla */
        { 6800, 6900, CONT_A, 0, 0 },
#endif
        { 9000, 9100, CONT_START, 0, 0 }, { 13000, 13100, CONT_START, 0, 0 },
        { 17000, 17100, CONT_START, 0, 0 }, { 21000, 21100, CONT_START, 0, 0 },
        { 22000, 25800, CONT_DPAD_RIGHT, 0, 0 },
        { 26000, 26300, CONT_START, 255, 255 },        /* menu de pausa */
        { 27000, 27100, CONT_DPAD_DOWN, 0, 0 },        /* -> Guardar estado */
        { 27300, 27400, CONT_DPAD_DOWN, 0, 0 },        /* -> Cargar estado */
        { 27600, 27700, CONT_DPAD_DOWN, 0, 0 },        /* -> Copiar partida */
        { 27900, 28000, CONT_DPAD_DOWN, 0, 0 },        /* -> Opciones */
        { 28300, 28400, CONT_A, 0, 0 },                /* abrir Opciones */
        { 29300, 29400, CONT_B, 0, 0 },                /* volver a la pausa */
        { 29700, 29800, CONT_B, 0, 0 },                /* volver al juego */
        { 30500, 40000, CONT_DPAD_RIGHT, 0, 0 },
    };
    for (unsigned i = 0; i < sizeof s / sizeof s[0]; i++)
        if (t >= s[i].t0 && t < s[i].t1) { p->held |= s[i].b; if (s[i].lt) p->ltrig = s[i].lt; if (s[i].rt) p->rtrig = s[i].rt; }
    int menu = t >= 25500 && t < 30300;                           /* menu de pausa abierto: nada de A/X automaticos */
    if (t > 22000 && !menu && (t / 300) % 3 == 0) p->held |= CONT_A;   /* saltar/atacar de vez en cuando */
    if (t > 22000 && !menu && (t / 450) % 4 == 1) p->held |= CONT_X;
}
#endif

void input_read(pad_t *p) {
    memset(p, 0, sizeof *p);
    maple_device_t *dev = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
    if (!dev) return;
    cont_state_t *st = (cont_state_t *)maple_dev_status(dev);
    if (!st) return;
    p->present = 1;
    p->held = st->buttons;
    p->ltrig = st->ltrig; p->rtrig = st->rtrig;
    p->joyx = st->joyx; p->joyy = st->joyy;
#ifdef WSDC_AUTOTEST
    autotest(p);
#endif
}

/* direcciones 0..3 = arriba, derecha, abajo, izquierda -> bit del grupo (1<<d) */
static uint16_t dirs_rot(int up, int right, int down, int left, int shift) {
    int d[4] = { up, right, down, left };
    uint16_t m = 0;
    for (int i = 0; i < 4; i++) if (d[i]) m |= (uint16_t)(1u << ((i + shift) & 3));
    return m;
}

uint16_t input_to_ws(const pad_t *p, int rot, int swap_ab) {
    if (!p->present) return 0;
    uint32_t b = p->held;
    int du = (b & CONT_DPAD_UP) != 0, dr = (b & CONT_DPAD_RIGHT) != 0, dd = (b & CONT_DPAD_DOWN) != 0, dl = (b & CONT_DPAD_LEFT) != 0;
    int su = p->joyy < -64, sd = p->joyy > 64, sl = p->joyx < -64, sr = p->joyx > 64;
    uint16_t k = 0;
    int wa, wb;
    if (rot == GPU_ROT_NONE) {
        uint16_t pad = dirs_rot(du, dr, dd, dl, 0);
        if (p->ltrig > 128) k |= pad << 4; else k |= pad;                 /* L: la cruceta pasa al grupo Y */
        k |= dirs_rot(su, sr, sd, sl, 0) << 4;
        wa = (b & (CONT_A | CONT_Y)) != 0;
        wb = (b & (CONT_B | CONT_X)) != 0;
    } else {
        int sh = rot == GPU_ROT_CCW ? 1 : 3;                              /* arriba de la pantalla -> Y2 (CCW) / Y4 (CW) */
        k |= dirs_rot(du, dr, dd, dl, sh) << 4;                           /* grupo Y */
        k |= dirs_rot(su || (b & CONT_Y), sr || (b & CONT_B), sd || (b & CONT_A), sl || (b & CONT_X), sh);  /* grupo X */
        wa = p->rtrig > 128;
        wb = p->ltrig > 128;
    }
    if (swap_ab) { int t = wa; wa = wb; wb = t; }
    if (wa) k |= WS_A;
    if (wb) k |= WS_B;
    if (b & CONT_START) k |= WS_START;
    return k;
}

int input_menu_combo(const pad_t *p) {
    return p->present && p->ltrig > 200 && p->rtrig > 200 && (p->held & CONT_START);
}

int input_nav(const pad_t *p) {
    static uint32_t prev;
    static int rep_dir, rep_t;
    uint32_t b = p->present ? p->held : 0;
    /* el stick tambien navega */
    if (p->present) {
        if (p->joyy < -80) b |= CONT_DPAD_UP;
        if (p->joyy > 80) b |= CONT_DPAD_DOWN;
        if (p->joyx < -80) b |= CONT_DPAD_LEFT;
        if (p->joyx > 80) b |= CONT_DPAD_RIGHT;
    }
    uint32_t edge = b & ~prev;
    int k = 0;
    if (edge & CONT_A) k |= K_A;
    if (edge & CONT_B) k |= K_B;
    if (edge & CONT_X) k |= K_X;
    if (edge & CONT_Y) k |= K_Y;
    if (edge & CONT_START) k |= K_START;
    static const uint32_t dbit[4] = { CONT_DPAD_UP, CONT_DPAD_DOWN, CONT_DPAD_LEFT, CONT_DPAD_RIGHT };
    static const int dk[4] = { K_UP, K_DOWN, K_LEFT, K_RIGHT };
    int cur = -1;
    for (int i = 0; i < 4; i++) if (b & dbit[i]) { cur = i; break; }
    if (cur < 0) rep_dir = -1;
    else if (edge & dbit[cur]) { k |= dk[cur]; rep_dir = cur; rep_t = 0; }
    else if (cur == rep_dir) {                      /* repeticion: tras 18 frames, cada 4 */
        rep_t++;
        if (rep_t >= 18 && (rep_t - 18) % 4 == 0) k |= dk[cur];
    }
    prev = b;
    return k;
}
