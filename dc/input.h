/* wsdc - mando de Dreamcast. */
#ifndef WSDC_INPUT_H
#define WSDC_INPUT_H
#include <stdint.h>

/* Botones "de menu" ya con flanco y autorrepeticion (para navegar). */
enum { K_UP = 1, K_DOWN = 2, K_LEFT = 4, K_RIGHT = 8, K_A = 16, K_B = 32, K_START = 64, K_X = 128, K_Y = 256 };

typedef struct {
    uint32_t held;      /* botones de la Dreamcast pulsados (CONT_*) */
    int ltrig, rtrig, joyx, joyy;
    int present;
} pad_t;

void input_read(pad_t *p);
/* Mando -> botones de WonderSwan. rot = GPU_ROT_* (en vertical las direcciones giran con la pantalla).
 * swap_ab intercambia A y B. */
uint16_t input_to_ws(const pad_t *p, int rot, int swap_ab);
/* L + R + START: abrir el menu */
int input_menu_combo(const pad_t *p);
/* Navegacion de menus: devuelve K_* con flanco de subida y repeticion para las direcciones. */
int input_nav(const pad_t *p);
#endif
