/* Benchmark: bucle sintetico mixto (lodsw, add, shl, mov a memoria, and, loop). */
#include "../core/ws.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

int main(void) {
    static uint8_t rom[0x20000];
    memset(rom, 0xFF, sizeof rom);
    static const uint8_t prog[] = {
        0xBE, 0x00, 0x03,             /* mov si,0x300 */
        0xB9, 0x00, 0x01,             /* mov cx,0x100 */
        0xAD,                         /* lodsw */
        0x01, 0xC3,                   /* add bx,ax */
        0xD1, 0xE3,                   /* shl bx,1 */
        0x89, 0x1C,                   /* mov [si],bx */
        0x81, 0xE6, 0xFF, 0x03,       /* and si,0x3FF */
        0xE2, 0xF3,                   /* loop */
        0xEB, 0xEB                    /* jmp start */
    };
    memcpy(rom + 0x10000, prog, sizeof prog);
    uint8_t *foot = rom + 0x20000 - 16;
    foot[0] = 0xEA; foot[4] = 0xF0; foot[1] = foot[2] = foot[3] = 0; foot[7] = 0; foot[12] = 0;
    ws_t *w = ws_create();
    ws_load_rom(w, rom, sizeof rom);
    ws_out(w, 0x14, 1); ws_out(w, 0x00, 7);
    const int frames = 2000;
    struct timespec a, b;
    clock_gettime(CLOCK_MONOTONIC, &a);
    for (int i = 0; i < frames; i++) ws_run_frame(w);
    clock_gettime(CLOCK_MONOTONIC, &b);
    double s = (b.tv_sec - a.tv_sec) + (b.tv_nsec - a.tv_nsec) / 1e9;
    double ips = ws_icount(w) / s;
    printf("%d frames en %.3f s -> %.0f fps (%.1fx tiempo real, 75.47 fps = 1x)\n", frames, s, frames / s, frames / s / 75.47);
    printf("%.1f M instrucciones/s emuladas, %.1f instr/frame\n", ips / 1e6, (double)ws_icount(w) / frames);
    return 0;
}
