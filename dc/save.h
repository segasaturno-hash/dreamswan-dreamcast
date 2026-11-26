/* wsdc - partidas en la VMU: SRAM/EEPROM del cartucho y EEPROM interna, comprimidas, un fichero por juego. */
#ifndef WSDC_SAVE_H
#define WSDC_SAVE_H
#include <stddef.h>
#include <stdint.h>
#include "../core/ws.h"

/* Al cargar una ROM: identifica el juego (CRC32 de la ROM) y su titulo. */
void save_attach(ws_t *ws, const uint8_t *rom, size_t rom_len, const char *title);
void save_detach(void);
/* Lee la partida de la VMU si existe. Devuelve 1 si se cargo. */
int save_load(void);
/* Llamar cada frame: guarda solo cuando el juego lleva 2 s sin escribir en su memoria de partida. */
void save_poll(void);
/* Guarda ya si hay cambios (menu, cambio de ROM, salir). */
void save_flush(void);

/* Resultado de la ultima operacion, para el aviso en pantalla (NULL si no hay nada nuevo que contar). */
const char *save_take_message(void);
void save_set_message(const char *m);   /* lo usan tambien los estados guardados */
const char *save_file_id(void);         /* "WS" + CRC32 de la ROM */
const char *save_title(void);
#endif
