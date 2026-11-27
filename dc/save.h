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

/* Permiso: con el ajuste "Preguntar", un juego sin partida en la VMU no la crea solo. Si save_needs_answer() es 1, el
 * frontal pregunta (save_blocks() da el tamano) y llama a save_answer(si/no). save_force() = copiar ya (menu). */
int save_needs_answer(void);
void save_answer(int yes);
int save_blocks(void);
const char *save_force(void);

/* Resultado de la ultima operacion, para el aviso en pantalla (NULL si no hay nada nuevo que contar). */
const char *save_take_message(void);
void save_set_message(const char *m);   /* lo usan tambien los estados guardados */
const char *save_file_id(void);         /* "WS" + CRC32 de la ROM */
const char *save_title(void);
#endif
