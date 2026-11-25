/* Ventanas del LCD: FG (dentro/fuera/vacia/desactivada) y sprites (ventana + bit 12 por sprite). */
#include "scene_ref.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FALLO: " __VA_ARGS__); printf("\n"); fails++; } } while (0)

/* mismo calculo que el nucleo: nivel de 4 bits expandido a RGB565 (exacto con la paleta ARGB4444 de la PVR) */
static uint16_t gray(int s) { int v = 15 - s; return (uint16_t)(((v * 31 / 15) << 11) | ((v * 63 / 15) << 5) | (v * 31 / 15)); }
#define BG  gray(3)
#define FG  gray(7)
#define SPR gray(4)

static void spr(ws_t *w, int i, int x, int y, int outside) {
    unsigned attr = 3 | (0 << 9) | 0x2000 | (outside ? 0x1000 : 0);     /* tile 3, paleta de sprite 8, delante del FG */
    ws_poke(w, 0x1400 + i * 4, attr & 0xFF); ws_poke(w, 0x1401 + i * 4, attr >> 8);
    ws_poke(w, 0x1402 + i * 4, y); ws_poke(w, 0x1403 + i * 4, x);
}

static ws_t *setup_img(const uint8_t *img, int n) {
    static uint8_t rom[0x20000];
    memset(rom, 0xFF, sizeof rom);
    if (img) memcpy(rom + 0x10000, img, n); else { rom[0x10000] = 0xEB; rom[0x10001] = 0xFE; }
    uint8_t *f = rom + 0x20000 - 16;
    f[0] = 0xEA; f[1] = f[2] = f[3] = 0; f[4] = 0xF0; f[7] = 0; f[11] = 0; f[12] = 0;
    ws_t *w = ws_create();
    ws_load_rom(w, rom, sizeof rom);
    ws_out(w, 0x14, 1);
    ws_out(w, 0x07, 0x20);                                       /* BG en 0x0000, FG en 0x1000 */
    ws_out(w, 0x20, 0x30); ws_out(w, 0x21, 0x07);                /* paleta 0: c1 = sombra 3, c2 = sombra 7 */
    ws_out(w, 0x30, 0x00); ws_out(w, 0x31, 0x40);                /* paleta 8: c3 = sombra 4 */
    for (int r = 0; r < 8; r++) {                                /* tile 1 = indice 1, tile 2 = indice 2, tile 3 = indice 3 */
        ws_poke(w, 0x2000 + 16 + r * 2, 0xFF);
        ws_poke(w, 0x2000 + 32 + r * 2 + 1, 0xFF);
        ws_poke(w, 0x2000 + 48 + r * 2, 0xFF); ws_poke(w, 0x2000 + 48 + r * 2 + 1, 0xFF);
    }
    for (int i = 0; i < 1024; i++) {
        ws_poke(w, 0x0000 + i * 2, 1); ws_poke(w, 0x0001 + i * 2, 0);      /* BG: tile 1 */
        ws_poke(w, 0x1000 + i * 2, 2); ws_poke(w, 0x1001 + i * 2, 0);      /* FG: tile 2 */
    }
    ws_out(w, 0x04, 0x0A); ws_out(w, 0x05, 0); ws_out(w, 0x06, 0);
    ws_out(w, 0x08, 40); ws_out(w, 0x09, 30); ws_out(w, 0x0A, 79); ws_out(w, 0x0B, 69);     /* FG: x 40..79, y 30..69 */
    ws_out(w, 0x0C, 40); ws_out(w, 0x0D, 30); ws_out(w, 0x0E, 79); ws_out(w, 0x0F, 69);     /* sprites: misma zona */
    return w;
}

static ws_t *setup(void) { return setup_img(0, 0); }

static uint16_t px(ws_t *w, int x, int y) { return ws_video(w)[y * WS_STRIDE + x]; }


/* ---- escena (PVR) contra software: mismo programa, mismas entradas, comparacion pixel a pixel ---- */
static void both(ws_t *A, ws_t *B, int port, int v) { ws_out(A, port, v); ws_out(B, port, v); }

static long compare(ws_t *A, ws_t *B, int frames, const char *what, int *maxbands, int *fallbacks) {
    static uint16_t comp[WS_STRIDE * WS_H];
    long bad = 0;
    for (int f = 0; f < frames; f++) {
        ws_run_visible(A); ws_run_frame(B);
        const ws_scene_t *sc = ws_scene(A);
        sync_atlas(A, sc);
        memset(comp, 0, sizeof comp);
        raster_scene(sc, comp);
        for (int y = sc->sw_from; y < WS_H; y++) memcpy(comp + y * WS_STRIDE, ws_video(A) + y * WS_STRIDE, WS_STRIDE * 2);
        if (sc->nbands > *maxbands) *maxbands = sc->nbands;
        if (sc->sw_from < WS_H) (*fallbacks)++;
        int n = 0;
        for (int y = 0; y < WS_H; y++)
            for (int x = 0; x < WS_W; x++)
                if (comp[y * WS_STRIDE + x] != ws_video(B)[y * WS_STRIDE + x]) {
                    if (!n && !bad) printf("   %s frame %d: primer pixel distinto (%d,%d) escena=%04x sw=%04x\n", what, f, x, y, comp[y * WS_STRIDE + x], ws_video(B)[y * WS_STRIDE + x]);
                    n++;
                }
        bad += n;
        ws_run_vblank(A);
    }
    return bad;
}

static void spr_both(ws_t *A, ws_t *B, int i, int x, int y, int outside, int hf, int vf, int behind) {
    unsigned attr = 3 | (outside ? 0x1000 : 0) | (behind ? 0 : 0x2000) | (hf ? 0x4000 : 0) | (vf ? 0x8000 : 0);
    ws_t *t[2] = { A, B };
    for (int k = 0; k < 2; k++) {
        ws_poke(t[k], 0x1400 + i * 4, attr & 0xFF); ws_poke(t[k], 0x1401 + i * 4, attr >> 8);
        ws_poke(t[k], 0x1402 + i * 4, y); ws_poke(t[k], 0x1403 + i * 4, x);
    }
}

static void scene_tests(void) {
    int maxb = 0, fbk = 0; long bad = 0;
    ws_t *A = setup(), *B = setup();
    ws_set_scene_mode(A, 1);
    for (int i = 0; i < 12; i++) spr_both(A, B, i, 8 + i * 17, 20 + i * 9, i & 1, i & 2, i & 4, i % 3 == 0);
    both(A, B, 0x06, 12);
    static const int ds[] = { 0x07, 0x27, 0x37, 0x0F, 0x2F, 0x3F, 0x07 | 8, 0x1F };
    static const uint8_t wins[][4] = { {40, 30, 79, 69}, {0, 0, 223, 143}, {100, 10, 60, 120}, {200, 130, 250, 255}, {0, 70, 223, 70}, {222, 0, 223, 143} };
    for (unsigned d = 0; d < sizeof ds / sizeof *ds; d++)
        for (unsigned k = 0; k < sizeof wins / sizeof *wins; k++) {
            for (int j = 0; j < 4; j++) { both(A, B, 0x08 + j, wins[k][j]); both(A, B, 0x0C + j, wins[(k + 2) % 6][j]); }
            both(A, B, 0x00, ds[d]);
            bad += compare(A, B, 2, "estatica", &maxb, &fbk);
        }
    CHECK(bad == 0, "escena == software con ventanas estaticas (%ld px distintos)", bad);
    ws_destroy(A); ws_destroy(B);

    /* ---- cambios de ventana a mitad de frame: una IRQ de hblank mueve el borde derecho en cada linea ---- */
    static const uint8_t main_code[] = {
        0x31, 0xC0, 0x8E, 0xD8,                                  /* xor ax,ax ; mov ds,ax */
        0xC7, 0x06, 0x9C, 0x00, 0x00, 0x01,                      /* mov word [0x9C], 0x0100  (vector 0x27) */
        0xC7, 0x06, 0x9E, 0x00, 0x00, 0xF0,                      /* mov word [0x9E], 0xF000 */
        0xB0, 0x20, 0xE6, 0xB0,                                  /* out B0, 0x20 */
        0xB0, 0x80, 0xE6, 0xB2,                                  /* out B2, 0x80  (hblank) */
        0xB0, 0x01, 0xE6, 0xA4, 0x30, 0xC0, 0xE6, 0xA5,          /* contador de hblank = 1 */
        0xB0, 0x03, 0xE6, 0xA2,                                  /* activar + repetir */
        0xFB, 0xF4, 0xEB, 0xFD                                   /* sti ; hlt ; jmp -3 */
    };
    static const uint8_t handler[] = {
        0x50, 0xA0, 0x10, 0x81, 0x04, 0x07, 0xA2, 0x10, 0x81,    /* push ax ; al=[0x8110]; add al,7 ; [0x8110]=al (fuera de mapas/OAM/tiles: solo cambian los puertos) */
        0xE6, 0x0A, 0xE6, 0x0E,                                  /* out 0A,al ; out 0E,al */
        0xB0, 0x80, 0xE6, 0xB6, 0x58, 0xCF                       /* ack ; pop ax ; iret */
    };
    uint8_t img[0x200];
    memset(img, 0x90, sizeof img);
    memcpy(img, main_code, sizeof main_code);
    memcpy(img + 0x100, handler, sizeof handler);
    for (int limit = 0; limit < 2; limit++) {
        int mb = 0, fb = 0; long b2 = 0;
        A = setup_img(img, sizeof img); B = setup_img(img, sizeof img);
        ws_set_scene_mode(A, 1);
        ws_set_scene_band_limit(A, limit ? 144 : 32);
        for (int i = 0; i < 12; i++) spr_both(A, B, i, 8 + i * 17, 20 + i * 9, i & 1, i & 2, i & 4, i % 3 == 0);
        both(A, B, 0x06, 12);
        both(A, B, 0x08, 20); both(A, B, 0x09, 10); both(A, B, 0x0A, 0); both(A, B, 0x0B, 130);
        both(A, B, 0x0C, 10); both(A, B, 0x0D, 0); both(A, B, 0x0E, 0); both(A, B, 0x0F, 143);
        static const int d2[] = { 0x2F, 0x3F, 0x0F, 0x37 };
        for (unsigned d = 0; d < 4; d++) { both(A, B, 0x00, d2[d]); b2 += compare(A, B, 6, "mitad de frame", &mb, &fb); }
        printf("   hblank cambia la ventana en cada linea (limite %d bandas): max %d bandas, %d frames con respaldo software, %ld px distintos\n", limit ? 144 : 32, mb, fb, b2);
        CHECK(b2 == 0, "escena == software con ventanas cambiando a mitad de frame (limite %d): %ld px", limit ? 144 : 32, b2);
        CHECK(mb > 1, "el caso de mitad de frame debe producir mas de una banda (%d)", mb);
        ws_destroy(A); ws_destroy(B);
    }
}

int main(void) {
    ws_t *w = setup();

    /* sin ventana: el FG cubre todo */
    ws_out(w, 0x00, 0x03); ws_run_frame(w);
    CHECK(px(w, 0, 0) == FG && px(w, 50, 50) == FG && px(w, 223, 143) == FG, "sin ventana: FG en todas partes");

    /* ventana activada, dentro: FG solo en x 40..79, y 30..69 (limites inclusivos) */
    ws_out(w, 0x00, 0x23); ws_run_frame(w);
    CHECK(px(w, 40, 30) == FG && px(w, 79, 69) == FG && px(w, 60, 50) == FG, "dentro: esquinas y centro con FG");
    CHECK(px(w, 39, 30) == BG && px(w, 80, 30) == BG && px(w, 40, 29) == BG && px(w, 40, 70) == BG && px(w, 79, 70) == BG,
          "dentro: un pixel fuera de cada borde muestra el BG");
    CHECK(px(w, 0, 0) == BG && px(w, 223, 143) == BG, "dentro: lejos de la ventana, BG");

    /* fuera */
    ws_out(w, 0x00, 0x33); ws_run_frame(w);
    CHECK(px(w, 40, 30) == BG && px(w, 79, 69) == BG && px(w, 60, 50) == BG, "fuera: dentro de la ventana, BG");
    CHECK(px(w, 39, 30) == FG && px(w, 80, 30) == FG && px(w, 40, 29) == FG && px(w, 79, 70) == FG, "fuera: justo fuera de los bordes, FG");
    CHECK(px(w, 0, 0) == FG && px(w, 223, 143) == FG, "fuera: lejos, FG");

    /* ventana vacia (izquierda > derecha): dentro = nada, fuera = todo */
    ws_out(w, 0x08, 80); ws_out(w, 0x0A, 79);
    ws_out(w, 0x00, 0x23); ws_run_frame(w);
    CHECK(px(w, 60, 50) == BG && px(w, 0, 0) == BG, "ventana vacia, dentro: sin FG");
    ws_out(w, 0x00, 0x33); ws_run_frame(w);
    CHECK(px(w, 60, 50) == FG && px(w, 0, 0) == FG, "ventana vacia, fuera: FG en todas partes");
    ws_out(w, 0x08, 40); ws_out(w, 0x0A, 79);

    /* sprites: ventana activada (bit 3), FG desactivado para ver los sprites sobre el BG.
       A (60,50) dentro, bit12=0 -> visible. B (100,50) fuera, bit12=0 -> oculto.
       C (120,50) fuera, bit12=1 -> visible. D (60,60) dentro, bit12=1 -> oculto. */
    spr(w, 0, 60, 50, 0); spr(w, 1, 100, 50, 0); spr(w, 2, 120, 50, 1); spr(w, 3, 60, 60, 1);
    ws_out(w, 0x06, 4);
    /* la tabla de sprites se copia en la linea 142: los cambios se ven en el frame siguiente (como el hardware) */
    ws_out(w, 0x00, 0x0D); ws_run_frame(w); ws_run_frame(w);
    CHECK(px(w, 60, 50) == SPR, "sprite A (dentro, bit12=0) visible (%04x)", px(w, 60, 50));
    CHECK(px(w, 100, 50) == BG, "sprite B (fuera, bit12=0) oculto (%04x)", px(w, 100, 50));
    CHECK(px(w, 120, 50) == SPR, "sprite C (fuera, bit12=1) visible (%04x)", px(w, 120, 50));
    CHECK(px(w, 60, 60) == BG, "sprite D (dentro, bit12=1) oculto (%04x)", px(w, 60, 60));

    /* sin ventana de sprites el bit 12 no importa: todos visibles */
    ws_out(w, 0x00, 0x05); ws_run_frame(w);
    CHECK(px(w, 60, 50) == SPR && px(w, 100, 50) == SPR && px(w, 120, 50) == SPR && px(w, 60, 60) == SPR,
          "ventana de sprites desactivada: los 4 visibles");

    /* un sprite a caballo del borde izquierdo de la ventana se recorta por pixel */
    spr(w, 0, 36, 50, 0); ws_out(w, 0x06, 1);
    ws_out(w, 0x00, 0x0D); ws_run_frame(w); ws_run_frame(w);
    CHECK(px(w, 39, 50) == BG && px(w, 40, 50) == SPR && px(w, 43, 50) == SPR, "sprite a caballo del borde: recorte por pixel (%04x %04x)", px(w, 39, 50), px(w, 40, 50));

    ws_destroy(w);
    scene_tests();
    printf(fails ? "%d FALLOS\n" : "OK: ventanas (software y escena)\n", fails);
    return fails != 0;
}
