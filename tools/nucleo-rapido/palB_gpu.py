import sys
p = sys.argv[1]
s = open(p, encoding='utf-8').read()
def rep(old, new, n=1):
    global s
    assert s.count(old) == n, (old[:70], s.count(old))
    s = s.replace(old, new)

rep(" *  - Paleta de la PVR en ARGB4444 (exacta para los 12 bits de WS): bancos 0..15 opacos (BG), 16..31 con color 0 transparente.",
    " *  - Paleta de la PVR en ARGB4444 (exacta para los 12 bits de WS): bancos 0..15 opacos (BG), 16..31 con color 0 transparente.\n"
    " *    Si el juego cambia la paleta a mitad de frame, la version nueva va en los bancos 32..63 (mismo reparto) y las bandas\n"
    " *    siguientes (palset = 1) usan esas cabeceras.")
rep("static uint16_t last_pal[512];\nstatic int pal_valid;",
    "static uint16_t last_pal[512], last_palB[512];\nstatic int pal_valid, palB_valid;")
rep("static pvr_poly_hdr_t hdr_flat, hdr_strip, hdr_bg[2][16], hdr_pt[2][16];",
    "static pvr_poly_hdr_t hdr_flat, hdr_strip, hdr_bg[2][2][16], hdr_pt[2][2][16];   /* [atlas][juego de paleta][banco] */")
rep("static int g_pt, g_pal, g_cur = -1;", "static int g_pt, g_pal, g_ps, g_cur = -1;")
rep("""    for (int a = 0; a < 2; a++)
        for (int b = 0; b < 16; b++) {
            pvr_poly_cxt_txr(&c, PVR_LIST_OP_POLY, PVR_TXRFMT_PAL4BPP | PVR_TXRFMT_4BPP_PAL(b),
                             256, 256, atlas_vram[a], PVR_FILTER_NEAREST);
            set_state(&c);
            pvr_poly_compile(&hdr_bg[a][b], &c);
            pvr_poly_cxt_txr(&c, PVR_LIST_PT_POLY, PVR_TXRFMT_PAL4BPP | PVR_TXRFMT_4BPP_PAL(16 + b),
                             256, 256, atlas_vram[a], PVR_FILTER_NEAREST);
            set_state(&c);
            pvr_poly_compile(&hdr_pt[a][b], &c);
        }""", """    for (int a = 0; a < 2; a++)
        for (int ps = 0; ps < 2; ps++)
            for (int b = 0; b < 16; b++) {
                pvr_poly_cxt_txr(&c, PVR_LIST_OP_POLY, PVR_TXRFMT_PAL4BPP | PVR_TXRFMT_4BPP_PAL(32 * ps + b),
                                 256, 256, atlas_vram[a], PVR_FILTER_NEAREST);
                set_state(&c);
                pvr_poly_compile(&hdr_bg[a][ps][b], &c);
                pvr_poly_cxt_txr(&c, PVR_LIST_PT_POLY, PVR_TXRFMT_PAL4BPP | PVR_TXRFMT_4BPP_PAL(32 * ps + 16 + b),
                                 256, 256, atlas_vram[a], PVR_FILTER_NEAREST);
                set_state(&c);
                pvr_poly_compile(&hdr_pt[a][ps][b], &c);
            }""")
rep("void gpu_reset(void) { pal_valid = 0; }", "void gpu_reset(void) { pal_valid = 0; palB_valid = 0; }")
rep("""        memcpy(last_pal, sc->pal, sizeof last_pal);
        pal_valid = 1;
    }""", """        memcpy(last_pal, sc->pal, sizeof last_pal);
        pal_valid = 1;
    }
    if (sc->has_palB && (!palB_valid || memcmp(last_palB, sc->palB, sizeof last_palB))) {
        for (int i = 0; i < 512; i++) pvr_set_pal_entry(512 + i, sc->palB[i]);
        memcpy(last_palB, sc->palB, sizeof last_palB);
        palB_valid = 1;
    }""")
rep("""    int key = (g_pt << 8) | (ab << 4) | g_pal;
    if (key != g_cur) { gpu_emit_hdr(g_pt ? &hdr_pt[ab][g_pal] : &hdr_bg[ab][g_pal]); g_cur = key; }""",
"""    int key = (g_ps << 9) | (g_pt << 8) | (ab << 4) | g_pal;
    if (key != g_cur) { gpu_emit_hdr(g_pt ? &hdr_pt[ab][g_ps][g_pal] : &hdr_bg[ab][g_ps][g_pal]); g_cur = key; }""")
# juego de paleta de cada banda, en las dos listas
rep("""        const ws_band_t *b = &sc->band[bi];
        gpu_emit_hdr(&hdr_flat); g_cur = -1;""", """        const ws_band_t *b = &sc->band[bi];
        g_ps = b->palset;
        gpu_emit_hdr(&hdr_flat); g_cur = -1;""")
rep("""        const ws_band_t *b = &sc->band[bi];
        if (b->layers & 4) draw_sprites(sc, b, 0);""", """        const ws_band_t *b = &sc->band[bi];
        g_ps = b->palset;
        if (b->layers & 4) draw_sprites(sc, b, 0);""")
open(p, 'w', encoding='utf-8').write(s)
print("ok")
