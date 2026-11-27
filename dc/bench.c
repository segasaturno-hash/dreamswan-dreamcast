/* wsdc - banco de pruebas en la Dreamcast (make ... EXTRA=-DWSDC_BENCH): ejecuta la ROM /rd/game.ws 3000 frames con la
 * misma secuencia de botones que tests/regress.c, en modo escena con limite de 32 bandas (como la regresion), y saca por la
 * consola serie el tiempo por tramos y los hashes (deben coincidir con los del PC: escena 1868f007, audio 6d4170bc). */
#include <stdint.h>
/* secuencia de botones de tests/regress.c (tambien la usa el modo WSDC_REPLAY de dc/main.c) */
uint16_t bench_script(int f);
uint16_t bench_script(int f) {
    enum { X1 = 1, X2 = 2, X4 = 8, START = 256, A = 512, B = 1024 };
#ifdef WSDC_SCRIPT_BM
    /* Beat Mania (tests/test_paged.c): titulo, menus con X3 hasta una cancion, luego teclas variadas */
    if (f < 800) return 0;
    if (f < 806) return START;
    if (f < 3600) return (f % 150) < 6 ? 4 : 0;
    static const uint16_t keys[] = { A, B, X1, X2, X4, 16, 32, 64, 128 };
    return (f % 9) < 3 ? keys[(f / 9) % 9] : 0;
#endif
    if (f % 300 >= 290 && f < 2400) return START;
    if (f < 1500) return 0;
    uint16_t k = 0;
    int p = (f / 40) % 8;
    if (p < 5) k |= X2; else if (p == 6) k |= X4;
    if ((f / 25) % 3 == 0) k |= A;
    if ((f / 33) % 4 == 1) k |= B;
    if ((f / 200) % 5 == 4) k |= X1;
    return k;
}
#ifdef WSDC_BENCH
#include <kos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../core/ws.h"

static uint32_t fnv(uint32_t h, const void *p, size_t n) {
    const uint8_t *b = p;
    for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 16777619u; }
    return h;
}

static uint16_t script(int f) {     /* igual que tests/regress.c */
    if (f % 300 >= 290 && f < 2400) return WS_START;
    if (f < 1500) return 0;
    uint16_t k = 0;
    int p = (f / 40) % 8;
    if (p < 5) k |= WS_X2; else if (p == 6) k |= WS_X4;
    if ((f / 25) % 3 == 0) k |= WS_A;
    if ((f / 33) % 4 == 1) k |= WS_B;
    if ((f / 200) % 5 == 4) k |= WS_X1;
    return k;
}

/* Microbanco: bucles de 8 instrucciones iguales + LOOP, en una ROM sintetica. Da ns por instruccion emulada
 * (Flycast cobra ~1 ciclo de 5 ns por instruccion de SH4: ns/5 = instrucciones de SH4 por instruccion V30). */
static void micro(const char *name, const uint8_t *ins, int len) {
    static uint8_t rom[0x20000];
    memset(rom, 0x90, sizeof rom);
    uint8_t *p = rom + 0x10000;
    /* mov si,0x300 ; mov di,0x400 ; mov bx,0x10 ; xor ax,ax ; mov cx,0 (65536 vueltas) */
    static const uint8_t pre[] = { 0xBE, 0x00, 0x03, 0xBF, 0x00, 0x04, 0xBB, 0x10, 0x00, 0x31, 0xC0 };
    memcpy(p, pre, sizeof pre); p += sizeof pre;
    uint8_t *top = p;
    *p++ = 0xB9; *p++ = 0; *p++ = 0;                       /* mov cx,0 */
    uint8_t *loop = p;
    for (int i = 0; i < 8; i++) { memcpy(p, ins, len); p += len; }
    *p++ = 0xE2; *p = (uint8_t)(loop - (p + 1)); p++;      /* loop */
    *p++ = 0xEB; *p = (uint8_t)(top - (p + 1)); p++;       /* jmp top */
    uint8_t *foot = rom + 0x20000 - 16;
    foot[0] = 0xEA; foot[1] = foot[2] = 0; foot[3] = 0; foot[4] = 0xF0; foot[7] = 0; foot[12] = 0;
    ws_t *w = ws_create();
    ws_load_rom(w, rom, sizeof rom);
    ws_out(w, 0x14, 1);
    ws_run_frame(w);
    uint64_t i0 = ws_icount(w), t0 = timer_us_gettime64();
    for (int f = 0; f < 60; f++) ws_run_frame(w);
    uint64_t t1 = timer_us_gettime64(), i1 = ws_icount(w);
    printf("[micro] %-22s %4llu ns/instr\n", name, (unsigned long long)((t1 - t0) * 1000 / (i1 - i0 ? i1 - i0 : 1)));
    ws_destroy(w);
}

static void micro_all(void) {
    static const uint8_t nop[] = { 0x90 }, movrr[] = { 0x8B, 0xC3 }, movrm[] = { 0x8B, 0x44, 0x04 },
        movmr[] = { 0x89, 0x45, 0x02 }, addrr[] = { 0x03, 0xC3 }, addri[] = { 0x83, 0xC0, 0x05 },
        cmpmi[] = { 0x80, 0x7C, 0x02, 0x10 }, inc[] = { 0x40 }, jz[] = { 0x74, 0x00 }, pushpop[] = { 0x50, 0x58 },
        movri[] = { 0xB8, 0x34, 0x12 }, lods[] = { 0xAD }, shl[] = { 0xD1, 0xE0 }, movseg[] = { 0x8E, 0xC0 };
    micro("nop", nop, 1);
    micro("mov ax,bx", movrr, 2);
    micro("mov ax,[si+4]", movrm, 3);
    micro("mov [di+2],ax", movmr, 3);
    micro("mov ax,imm", movri, 3);
    micro("add ax,bx", addrr, 2);
    micro("add ax,imm8", addri, 3);
    micro("cmp byte [si+2],imm", cmpmi, 4);
    micro("inc ax", inc, 1);
    micro("jz +0", jz, 2);
    micro("push ax / pop ax", pushpop, 2);
    micro("lodsw", lods, 1);
    micro("shl ax,1", shl, 2);
    micro("mov es,ax", movseg, 2);
}

void bench_main(void) {
#ifdef WS_PROFILE
    micro_all();
#endif
    FILE *f = fopen("/rd/game.ws", "rb");
    if (!f) { printf("[bench] sin /rd/game.ws\n"); return; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *rom = malloc(n);
    if (fread(rom, 1, n, f) != (size_t)n) return;
    fclose(f);
    ws_t *w = ws_create();
    ws_load_rom(w, rom, n);
    free(rom);
    ws_set_scene_mode(w, 1);
    static int16_t ab[8192 * 2];
    uint32_t hv = 2166136261u, ha = 2166136261u;
    uint64_t t0 = timer_us_gettime64(), seg = t0;
    for (int i = 0; i < 3000; i++) {
        ws_set_input(w, script(i));
        ws_run_frame(w);
        int got = ws_audio_read(w, ab, 8192);
        ha = fnv(ha, ab, (size_t)got * 4);
        const ws_scene_t *sc = ws_scene(w);
        hv = fnv(hv, &sc->nquads, sizeof sc->nquads);
        hv = fnv(hv, sc->quads, sc->nquads * sizeof sc->quads[0]);
        if ((i + 1) % 600 == 0) {
            uint64_t t = timer_us_gettime64();
            printf("[bench] frames %4d-%4d: %llu us/frame", i - 598, i + 1, (unsigned long long)((t - seg) / 600));
#ifdef WS_DCPROF
            extern uint64_t ws_prof_acc[4];
            printf("  (cpu %llu  escena %llu  sonido %llu)", (unsigned long long)(ws_prof_acc[0] / 600000),
                   (unsigned long long)(ws_prof_acc[1] / 600000), (unsigned long long)(ws_prof_acc[2] / 600000));
            memset(ws_prof_acc, 0, sizeof ws_prof_acc);
#endif
            printf("\n");
            seg = t;
        }
    }
    printf("[bench] TOTAL %llu ms  video %08x audio %08x\n", (unsigned long long)((timer_us_gettime64() - t0) / 1000),
           (unsigned)hv, (unsigned)ha);
}
#endif
