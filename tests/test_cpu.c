/* Runner de vectores de CPU generados por tests/gen_vectors.py */
#include "../core/ws.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
    FILE *f = fopen(argc > 1 ? argv[1] : "tests/vectors.txt", "r");
    if (!f) { perror("vectors"); return 2; }
    ws_t *w = ws_create();
    ws_reset(w);   /* sin ROM: mapa de bancos al buffer ficticio */
    char line[512], name[32], hex[64], bar[4];
    int total = 0, fail = 0;
    while (fgets(line, sizeof line, f)) {
        unsigned r[4], fin, e[4], fe, mask;
        if (sscanf(line, "%31s %63s %x %x %x %x %x %3s %x %x %x %x %x %x", name, hex, &r[0], &r[1], &r[2], &r[3],
                   &fin, bar, &e[0], &e[1], &e[2], &e[3], &fe, &mask) != 14) continue;
        uint8_t code[16]; int n = strlen(hex) / 2;
        for (int i = 0; i < n; i++) { unsigned b; sscanf(hex + 2 * i, "%2x", &b); code[i] = b; }
        uint16_t regs[8] = { r[0], r[2], r[3], r[1], 0x2000, 0, 0, 0 };  /* AX CX DX BX SP ... */
        /* orden del indice interno: 0 AX, 1 CX, 2 DX, 3 BX */
        uint16_t fl = fin;
        ws_test_run(w, code, n, regs, &fl);
        unsigned got[4] = { regs[0], regs[3], regs[1], regs[2] };       /* ax bx cx dx */
        total++;
        int bad = 0;
        for (int i = 0; i < 4; i++) if (got[i] != e[i]) bad = 1;
        if ((fl & mask) != (fe & mask)) bad = 1;
        if (bad) {
            if (++fail <= 25)
                printf("FALLO %s %s in ax=%04x bx=%04x cx=%04x dx=%04x f=%04x\n   esperado ax=%04x bx=%04x cx=%04x dx=%04x f=%04x (mask %04x)\n   obtenido ax=%04x bx=%04x cx=%04x dx=%04x f=%04x\n",
                       name, hex, r[0], r[1], r[2], r[3], fin, e[0], e[1], e[2], e[3], fe & mask, mask,
                       got[0], got[1], got[2], got[3], fl & mask);
        }
    }
    printf("%d vectores, %d fallos\n", total, fail);
    return fail != 0;
}
