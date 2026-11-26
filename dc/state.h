/* wsdc - estados guardados (savestates): 3 ranuras por juego, en memoria (al instante) y en la VMU (persisten). */
#ifndef WSDC_STATE_H
#define WSDC_STATE_H
#include "../core/ws.h"

#define STATE_SLOTS 3

void state_attach(ws_t *ws, const char *file_id, const char *title);   /* file_id: "WS" + CRC de la ROM */
void state_detach(void);
void state_scan(void);                     /* mira que ranuras hay en la VMU (al abrir el menu) */
int state_used(int slot);                  /* 0..STATE_SLOTS-1 */
void state_desc(int slot, char *buf, int n);
/* Devuelven el mensaje para la pantalla. state_load pone *ok = 1 si se cargo. */
const char *state_save(int slot);
const char *state_load(int slot, int *ok);
#endif
