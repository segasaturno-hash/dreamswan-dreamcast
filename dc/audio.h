/* wsdc - salida de audio por la AICA (snd_stream de KOS). */
#ifndef WSDC_AUDIO_H
#define WSDC_AUDIO_H
#include "../core/ws.h"

#define AUDIO_RATE 24000        /* la WonderSwan mezcla a 24 kHz: mas no aporta calidad y cuesta CPU */

void audio_init(void);
void audio_attach(ws_t *ws);    /* NULL = silencio (menus, carga) */
void audio_poll(void);          /* llamar al menos cada ~30 ms */
void audio_pause(int on);       /* en pausa se da silencio y al volver se rellena antes de sonar */
void audio_suspend(void);       /* parar el stream (escrituras largas en la VMU) */
void audio_resume(void);        /* volver a arrancarlo (empieza en silencio) */
void audio_shutdown(void);
/* Estadisticas desde la ultima llamada: tramas que faltaron y tasa actual del nucleo. */
int audio_underruns(void);
int audio_rate_now(void);
#endif
