"""Segunda paleta (B) para un cambio de paleta a mitad de frame: las bandas siguientes usan los bancos 32-63 de la PVR."""
import sys
root = sys.argv[1]

def patch(path, pairs):
    s = open(path, encoding='utf-8').read()
    for old, new in pairs:
        assert s.count(old) == 1, (path, old[:70])
        s = s.replace(old, new)
    open(path, 'w', encoding='utf-8').write(s)

patch(root + "/core/ws.h", [
("""    uint8_t fgwin, sprwin;
    uint8_t fgw[4], sprw[4];
} ws_band_t;""", """    uint8_t fgwin, sprwin;
    uint8_t fgw[4], sprw[4];
    uint8_t palset;          /* 0 = paleta del inicio del frame (pal), 1 = paleta cambiada a mitad de frame (palB) */
} ws_band_t;"""),
("""    uint16_t pal[512];       /* ARGB4444, indice banco*16+color */""",
"""    uint16_t pal[512];       /* ARGB4444, indice banco*16+color */
    /* Si el juego cambia la paleta a mitad de frame, la version nueva va en palB (bancos 32..63 de la PVR) y las bandas
     * siguientes llevan palset = 1. Un segundo cambio en el mismo frame cae al respaldo por software (sw_reason 3). */
    int has_palB;
    uint16_t palB[512];"""),
])

patch(root + "/core/ws.c", [
("""static void scene_pal(ws_t *w) {
    ws_scene_t *sc = &w->scene;
    for (int p = 0; p < 16; p++) {
        int tr = w->color ? 1 : ((p & 4) != 0);          /* paleta con color 0 transparente */
        for (int c = 0; c < 16; c++) {
            uint16_t v = w->pcache12[p * 16 + c];
            sc->pal[p * 16 + c] = 0xF000 | v;
            sc->pal[256 + p * 16 + c] = (c == 0 && tr) ? v : (0xF000 | v);
        }
    }
}""", """static void scene_pal_to(ws_t *w, uint16_t *dst) {
    for (int p = 0; p < 16; p++) {
        int tr = w->color ? 1 : ((p & 4) != 0);          /* paleta con color 0 transparente */
        for (int c = 0; c < 16; c++) {
            uint16_t v = w->pcache12[p * 16 + c];
            dst[p * 16 + c] = 0xF000 | v;
            dst[256 + p * 16 + c] = (c == 0 && tr) ? v : (0xF000 | v);
        }
    }
}
static void scene_pal(ws_t *w) { scene_pal_to(w, w->scene.pal); }"""),
("""    b->lcd = w->io[0x14] & 1;
    if (!b->lcd) { b->bgc = 0xFFFF; b->layers = 0; }""", """    b->lcd = w->io[0x14] & 1;
    b->palset = (uint8_t)w->scene.has_palB;
    if (!b->lcd) { b->bgc = 0xFFFF; b->layers = 0; }"""),
("""    } else if (refresh_pal(w)) {
        fallback = 1; why = 3;                      /* la paleta de la PVR es global: no se puede cambiar a media imagen */
    } else {
        int ch = sig_changed(w);
        ch |= map_dirty(w);
        ch |= mf;                                   /* versiones B nuevas: las bandas siguientes las usan */""",
"""    } else if ((pch = refresh_pal(w)) && sc->has_palB) {
        fallback = 1; why = 3;                      /* segundo cambio de paleta en el frame: la PVR solo tiene sitio para dos */
    } else {
        if (pch) { scene_pal_to(w, sc->palB); sc->has_palB = 1; }   /* las bandas desde aqui usan la paleta B */
        int ch = sig_changed(w);
        ch |= map_dirty(w);
        ch |= mf;                                   /* versiones B nuevas: las bandas siguientes las usan */
        ch |= pch;"""),
("""    int fallback = 0, why = 1, mf = 0;
    if (l == 0) {""", """    int fallback = 0, why = 1, mf = 0, pch = 0;
    if (l == 0) {"""),
("""        sc->ndirtyB = 0; memset(w->tvb, 0xFF, sizeof w->tvb);""",
"""        sc->ndirtyB = 0; memset(w->tvb, 0xFF, sizeof w->tvb);
        sc->has_palB = 0;"""),
])
print("ok")
