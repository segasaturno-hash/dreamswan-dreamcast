/* wsdc - frontend Dreamcast (KallistiOS + PVR).
 * Render por hardware: el nucleo describe cada frame como una escena (quads de tiles y sprites) y dc/gpu.c la
 * envia a la PVR con un atlas de tiles 4bpp en VRAM. El framebuffer por software solo se usa de respaldo.
 * Orden por frame (ver ws.h): ws_run_visible -> gpu_upload -> gpu_draw -> ws_run_vblank, asi la PVR dibuja
 * mientras se emula el vblank. */
#include <kos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../core/ws.h"
#include "gpu.h"

KOS_INIT_FLAGS(INIT_DEFAULT);
#ifdef WSDC_ROMDISK
extern uint8 romdisk[];
KOS_INIT_ROMDISK(romdisk);
#define ROM_PATH "/rd/game.ws"
#endif

#ifndef ROM_PATH
#define ROM_PATH "/cd/game.ws"
#endif

/* Mando -> botones de WonderSwan. En juegos horizontales la cruceta es el grupo X y con L pulsado pasa al grupo Y;
 * en juegos verticales es al reves (los juegos verticales usan el grupo Y como cruceta). */
static uint16_t read_input(int vertical) {
    maple_device_t *dev = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
    if (!dev) return 0;
    cont_state_t *st = (cont_state_t *)maple_dev_status(dev);
    if (!st) return 0;
    uint32_t b = st->buttons;
    uint16_t k = 0;
    int yg = (st->ltrig > 128) != (vertical != 0);
    if (b & CONT_DPAD_UP)    k |= yg ? WS_Y1 : WS_X1;
    if (b & CONT_DPAD_RIGHT) k |= yg ? WS_Y2 : WS_X2;
    if (b & CONT_DPAD_DOWN)  k |= yg ? WS_Y3 : WS_X3;
    if (b & CONT_DPAD_LEFT)  k |= yg ? WS_Y4 : WS_X4;
    if (b & CONT_A) k |= WS_A;
    if (b & CONT_B) k |= WS_B;
    if (b & CONT_START) k |= WS_START;
    return k;
}

/* Flanco de subida de X: en juegos verticales invierte el sentido del giro (el sentido correcto no esta verificado). */
static int x_pressed_edge(void) {
    static int prev;
    maple_device_t *dev = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
    cont_state_t *st = dev ? (cont_state_t *)maple_dev_status(dev) : NULL;
    int now = st && (st->buttons & CONT_X);
    int edge = now && !prev;
    prev = now;
    return edge;
}

/* ---- Audio: stream de la AICA alimentado desde el anillo del nucleo (44100 Hz, estereo, PCM16) ----
 * OJO: el callback de KOS pide y devuelve BYTES (snd_stream_fill), no muestras, con estereo intercalado.
 * Siempre se devuelve el tamano pedido (relleno con ceros si el anillo se vacia) para que el stream no se desfase.
 * Se sondea desde el bucle principal (sin hilos): el anillo del nucleo no es seguro entre hilos. */
#define AUDIO_RATE   44100
#define AUDIO_BUF    (16 << 10)                        /* bytes del stream: ~93 ms de colchon */
#define AUDIO_FRAMES (AUDIO_BUF / 4)

static ws_t *g_ws;
static int g_under;
uint64_t ws_prof_ns(void) { return timer_ns_gettime64(); }
static snd_stream_hnd_t g_snd = SND_STREAM_INVALID;
static int16_t g_abuf[AUDIO_FRAMES * 2] __attribute__((aligned(32)));

static void *audio_cb(snd_stream_hnd_t hnd, int req_bytes, int *got_bytes) {
    (void)hnd;
    int frames = req_bytes / 4;
    if (frames > AUDIO_FRAMES) frames = AUDIO_FRAMES;
    int got = ws_audio_read(g_ws, g_abuf, frames);
    if (got < frames) g_under += frames - got;
    if (got < frames) memset(g_abuf + got * 2, 0, (size_t)(frames - got) * 4);
    *got_bytes = frames * 4;
    return g_abuf;
}

static void audio_init(ws_t *ws) {
    g_ws = ws;
    ws_audio_set_rate(ws, AUDIO_RATE);
    if (snd_stream_init() < 0) { printf("wsdc: sin audio (snd_stream_init)\n"); return; }
    g_snd = snd_stream_alloc(audio_cb, AUDIO_BUF);
    if (g_snd == SND_STREAM_INVALID) { printf("wsdc: sin audio (snd_stream_alloc)\n"); return; }
    snd_stream_start(g_snd, AUDIO_RATE, 1);
}

static inline void audio_poll(void) { if (g_snd != SND_STREAM_INVALID) snd_stream_poll(g_snd); }

static void audio_shutdown(void) {
    if (g_snd != SND_STREAM_INVALID) { snd_stream_stop(g_snd); snd_stream_destroy(g_snd); }
    snd_stream_shutdown();
}

static int quit_requested(void) {
    maple_device_t *dev = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
    cont_state_t *st = dev ? (cont_state_t *)maple_dev_status(dev) : NULL;
    uint32_t all = CONT_A | CONT_B | CONT_X | CONT_Y | CONT_START;
    return st && (st->buttons & all) == all;
}

int main(int argc, char **argv) {
    (void)argc; (void)argv;

    FILE *f = fopen(ROM_PATH, "rb");
    if (!f) { printf("wsdc: no se encuentra %s\n", ROM_PATH); return 1; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *buf = malloc(n);
    if (!buf || fread(buf, 1, n, f) != (size_t)n) { fclose(f); printf("wsdc: lectura fallida\n"); return 1; }
    fclose(f);

    ws_t *ws = ws_create();
    if (!ws || ws_load_rom(ws, buf, n)) { printf("wsdc: ROM no valida\n"); return 1; }
    free(buf);   /* el nucleo guarda su propia copia */

    gpu_init();                    /* inicia la PVR con sus parametros propios (no llamar a pvr_init_defaults) */
    ws_set_scene_mode(ws, 1);
    audio_init(ws);
    int vertical = ws_is_vertical(ws);
    if (vertical) gpu_set_rotation(GPU_ROT_CW);

    const uint64_t frame_us = (uint64_t)(1000000.0 / WS_FPS);
    uint64_t next = timer_us_gettime64();

    while (!quit_requested()) {
        uint64_t now = timer_us_gettime64();
        int due = 0;
        /* La WonderSwan va a 75.47 Hz y la TV a 60/50: unos frames del refresco llevan 1 frame de emulacion
         * y otros 2. Tope de 3 para no entrar en espiral si vamos tarde. */
        while (next <= now && due < 3) { due++; next += frame_us; }
        if (next + 4 * frame_us < now) next = now;

        if (!due) { gpu_draw(ws); audio_poll(); continue; }   /* nada nuevo: se reenvia la escena (vsync) */

        if (vertical && x_pressed_edge()) gpu_set_rotation(gpu_rotation() == GPU_ROT_CW ? GPU_ROT_CCW : GPU_ROT_CW);
        ws_set_input(ws, read_input(vertical));
        uint64_t t0 = timer_us_gettime64();
        for (int i = 0; i < due - 1; i++) {            /* frames intermedios: se emulan sin render */
            ws_set_skip_render(ws, 1);
            ws_run_frame(ws);
        }
        ws_set_skip_render(ws, 0);
        ws_run_visible(ws);
        uint64_t t1 = timer_us_gettime64();
        gpu_upload(ws);
        uint64_t t2 = timer_us_gettime64();
        gpu_draw(ws);
        uint64_t t3 = timer_us_gettime64();
        ws_run_vblank(ws);
        uint64_t t4 = timer_us_gettime64();
        audio_poll();
        static uint64_t s_emu, s_up, s_draw, s_last; static int s_ef, s_rf;
        s_emu += (t1 - t0) + (t4 - t3); s_up += t2 - t1; s_draw += t3 - t2; s_ef += due; s_rf++;
        if (t4 - s_last >= 1000000) {
            printf("[st] emu %d f %llu us/f | vid %d upload %llu draw %llu us | under %d\n", s_ef,
                   (unsigned long long)(s_emu / (s_ef ? s_ef : 1)), s_rf, (unsigned long long)(s_up / s_rf),
                   (unsigned long long)(s_draw / s_rf), g_under);
            extern uint64_t ws_prof_acc[4];
            printf("[pr] cpu %llu scene %llu snd %llu us/f\n", (unsigned long long)(ws_prof_acc[0] / 1000 / s_ef),
                   (unsigned long long)(ws_prof_acc[1] / 1000 / s_ef), (unsigned long long)(ws_prof_acc[2] / 1000 / s_ef));
            memset(ws_prof_acc, 0, sizeof ws_prof_acc);
            s_emu = s_up = s_draw = 0; s_ef = s_rf = 0; s_last = t4; g_under = 0;
        }
    }

    audio_shutdown();
    ws_destroy(ws);
    gpu_shutdown();
    return 0;
}
