/* wsdc - ficheros en la VMU (los usan las partidas y los estados guardados). */
#ifndef WSDC_VMUFILE_H
#define WSDC_VMUFILE_H
#include <stdint.h>

int vmuf_present(void);                         /* hay alguna VMU */
int vmuf_free_blocks(void);                     /* bloques libres (-1 sin VMU) */
int vmuf_file_blocks(const char *fn);           /* bloques que ocupa un fichero (0 si no existe) */
/* Leer el directorio una vez para varias vmuf_file_blocks seguidas (cada lectura de la VMU tarda ~0,1 s). */
void vmuf_dir_cache(int on);
/* Paquete VMS (cabecera con icono "WS" y textos) alrededor de pay. *file con malloc. */
int vmuf_build(const char *desc_short, const char *desc_long, const uint8_t *pay, int len, uint8_t **file, int *flen);
/* Lee un fichero y devuelve su contenido sin la cabecera (malloc). 0 = ok. */
int vmuf_read_payload(const char *fn, uint8_t **pay, int *len);
/* Escribe en segundo plano (se queda con file). Antes de escribir comprueba que quepa (bloques libres mas los del
 * fichero que se sustituye). done(res, arg) se llama desde el hilo: 1 = ok, 0 = error de escritura, -1 = no cabe.
 * Devuelve -1 si ya hay una escritura en marcha o no hay VMU. */
int vmuf_write_async(const char *fn, uint8_t *file, int flen, void (*done)(int res, void *arg), void *arg);
int vmuf_busy(void);
void vmuf_wait(void);                           /* esperar a que termine la escritura en marcha */
#endif
