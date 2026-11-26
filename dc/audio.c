/* wsdc - audio por la AICA.
 * El nucleo deja muestras en su anillo (estereo int16) y el stream de KOS las pide en bloques de BLOCK tramas.
 * Problemas del montaje anterior (petardeo): bloques de 4096 tramas con el anillo casi vacio en el momento de pedir,
 * asi que casi cada bloque llevaba un trozo de ceros. Ahora:
 *  - Arranque con colchon: hasta tener BLOCK + TARGET tramas se da silencio (una sola vez, al empezar/reanudar).
 *  - Control de ritmo (DRC): tras cada bloque se mira cuanto queda en el anillo y se ajusta la frecuencia a la que
 *    el nucleo genera muestras (+-0,5 %, inaudible) para mantener TARGET tramas de reserva. Corrige la deriva entre
 *    el reloj de la emulacion y el de la AICA, que si no acaba en huecos o en descartes.
 *  - Si aun asi faltan muestras (CPU sin margen), se repite la ultima en vez de meter ceros: el chasquido es menor.
 * Todo se llama desde el hilo principal (el anillo del nucleo no es seguro entre hilos). */
#include <kos.h>
#include <string.h>
#include "audio.h"

#define BUF_BYTES 4096                 /* por canal en la RAM de la AICA: 2048 muestras = 85 ms a 24 kHz */
#define BLOCK     (BUF_BYTES / 4)      /* tramas que pide KOS cada vez (medio bufer): 1024 = 43 ms */
#define TARGET    768                  /* reserva deseada en el anillo tras cada bloque (32 ms) */

static ws_t *g_ws;
static snd_stream_hnd_t g_snd = SND_STREAM_INVALID;
static int16_t g_buf[BLOCK * 2 * 2] __attribute__((aligned(32)));
static int g_priming = 1, g_paused, g_under, g_rate = AUDIO_RATE;
static int16_t g_last[2];

static void set_rate(int hz) {
    g_rate = hz;
    if (g_ws) ws_audio_set_rate(g_ws, hz);
}

static void *audio_cb(snd_stream_hnd_t hnd, int req_bytes, int *got_bytes) {
    (void)hnd;
    int frames = req_bytes / 4;
    if (frames > BLOCK * 2) frames = BLOCK * 2;
    *got_bytes = frames * 4;
    if (!g_ws || g_paused) { memset(g_buf, 0, (size_t)frames * 4); g_last[0] = g_last[1] = 0; return g_buf; }

    if (g_priming) {                       /* sin colchon todavia: silencio y el nucleo sigue acumulando */
        if (ws_audio_avail(g_ws) < frames + TARGET) { memset(g_buf, 0, (size_t)frames * 4); return g_buf; }
        g_priming = 0;
    }
    int got = ws_audio_read(g_ws, g_buf, frames);
    if (got < frames) {
        g_under += frames - got;
        if (got) { g_last[0] = g_buf[got * 2 - 2]; g_last[1] = g_buf[got * 2 - 1]; }
        for (int i = got; i < frames; i++) { g_buf[i * 2] = g_last[0]; g_buf[i * 2 + 1] = g_last[1]; }
    } else {
        g_last[0] = g_buf[frames * 2 - 2]; g_last[1] = g_buf[frames * 2 - 1];
    }
    return g_buf;
}

void audio_init(void) {
    if (snd_stream_init() < 0) { printf("wsdc: sin audio (snd_stream_init)\n"); return; }
    g_snd = snd_stream_alloc(audio_cb, BUF_BYTES);
    if (g_snd == SND_STREAM_INVALID) { printf("wsdc: sin audio (snd_stream_alloc)\n"); return; }
    snd_stream_start(g_snd, AUDIO_RATE, 1);
}

void audio_attach(ws_t *ws) {
    g_ws = ws;
    g_priming = 1;
    g_paused = 0;
    set_rate(AUDIO_RATE);
}

void audio_pause(int on) {
    g_paused = on;
    if (!on) { g_priming = 1; if (g_ws) ws_audio_clear(g_ws); }
}

/* Ajuste de ritmo segun la reserva del anillo justo despues de que KOS se lleve un bloque. */
static void drc(void) {
    if (!g_ws || g_paused || g_priming) return;
    int fill = ws_audio_avail(g_ws);
    float e = (float)(fill - TARGET) / (float)TARGET;
    if (e > 1.0f) e = 1.0f;
    if (e < -1.0f) e = -1.0f;
    int hz = (int)(AUDIO_RATE * (1.0f - 0.005f * e) + 0.5f);
    if (hz != g_rate) set_rate(hz);
}

void audio_poll(void) {
    if (g_snd == SND_STREAM_INVALID) return;
    int before = g_ws ? ws_audio_avail(g_ws) : 0;
    snd_stream_poll(g_snd);
    int after = g_ws ? ws_audio_avail(g_ws) : 0;
    if (after < before) drc();             /* KOS ha pedido un bloque */
}

/* Para el stream (p. ej. mientras se escribe en la VMU y no se puede atender) y lo vuelve a arrancar en silencio. */
void audio_suspend(void) { if (g_snd != SND_STREAM_INVALID) snd_stream_stop(g_snd); }
void audio_resume(void) {
    if (g_snd == SND_STREAM_INVALID) return;
    g_priming = 1;
    if (g_ws) ws_audio_clear(g_ws);
    snd_stream_start(g_snd, AUDIO_RATE, 1);
}

void audio_shutdown(void) {
    if (g_snd != SND_STREAM_INVALID) { snd_stream_stop(g_snd); snd_stream_destroy(g_snd); g_snd = SND_STREAM_INVALID; }
    snd_stream_shutdown();
}

int audio_underruns(void) { int u = g_under; g_under = 0; return u; }
int audio_rate_now(void) { return g_rate; }
