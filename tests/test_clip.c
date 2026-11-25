/* clip_regions: para ventanas y bandas, los rectangulos cubren EXACTAMENTE los pixeles que manda la regla
 * (dentro/fuera, coordenadas inclusivas, ventana vacia) y no se solapan. Exhaustivo en posiciones pequenas. */
#include "../dc/clip.h"
#include <stdio.h>
#include <string.h>

int main(void) {
    long cases = 0, bad = 0;
    static const int xs[] = { 0, 1, 7, 40, 100, 222, 223, 224, 255 };
    static const int ys[] = { 0, 1, 29, 30, 70, 142, 143, 144, 200 };
    static const int bands[][2] = { {0, 144}, {0, 1}, {30, 31}, {20, 80}, {143, 144}, {50, 120}, {0, 30}, {70, 144} };
    for (int mode = 0; mode < 3; mode++)
    for (unsigned il = 0; il < sizeof xs / sizeof *xs; il++)
    for (unsigned ir = 0; ir < sizeof xs / sizeof *xs; ir++)
    for (unsigned it = 0; it < sizeof ys / sizeof *ys; it++)
    for (unsigned ib = 0; ib < sizeof ys / sizeof *ys; ib++)
    for (unsigned k = 0; k < sizeof bands / sizeof *bands; k++) {
        uint8_t win[4] = { (uint8_t)xs[il], (uint8_t)ys[it], (uint8_t)xs[ir], (uint8_t)ys[ib] };
        int by0 = bands[k][0], by1 = bands[k][1];
        clip_rect_t rc[4];
        int n = clip_regions(mode, win, by0, by1, rc);
        cases++;
        if (n < 0 || n > 4) { bad++; continue; }
        static unsigned char cov[144][WS_W];
        memset(cov, 0, sizeof cov);
        for (int i = 0; i < n; i++)
            for (int y = rc[i].y0; y < rc[i].y1; y++)
                for (int x = rc[i].x0; x < rc[i].x1; x++)
                    if (y >= 0 && y < 144 && x >= 0 && x < WS_W) cov[y][x]++; else bad++;
        for (int y = by0; y < by1; y++)
            for (int x = 0; x < WS_W; x++) {
                int in = x >= win[0] && x <= win[2] && y >= win[1] && y <= win[3];
                int want = mode == 0 ? 1 : mode == 1 ? in : !in;
                if (cov[y][x] != want) { if (++bad < 6) printf("FALLO modo %d win {%d,%d,%d,%d} banda [%d,%d) pixel (%d,%d): cubierto %d, esperado %d\n", mode, win[0], win[1], win[2], win[3], by0, by1, x, y, cov[y][x], want); }
            }
        for (int y = 0; y < 144; y++)
            if (y < by0 || y >= by1) for (int x = 0; x < WS_W; x++) if (cov[y][x]) bad++;
    }
    printf(bad ? "%ld FALLOS en %ld casos\n" : "OK: clip_regions (%ld casos)\n", bad ? bad : cases, cases);
    return bad != 0;
}
