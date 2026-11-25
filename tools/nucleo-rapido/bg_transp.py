"""La capa BG (pantalla 1) tambien tiene el color 0 transparente (color: todas las paletas; mono: paletas 4-7 y 12-15):
deja ver el color de fondo del puerto 0x01. Software (draw_layer), escena (gen_layer) y PVR (BG en la lista PT)."""
import sys
root = sys.argv[1]
def patch(path, pairs):
    s = open(path, encoding='utf-8').read()
    for old, new in pairs:
        assert s.count(old) == 1, (path, old[:70], s.count(old))
        s = s.replace(old, new)
    open(path, 'w', encoding='utf-8').write(s)

patch(root + "/core/ws.c", [
("""        if (!fg) {                                    /* BG: sin transparencia ni mascara de opacidad */
            uint16_t *d = line + x;
            if (!hf) for (int i = 0; i < n; i++) d[i] = pc[(pix >> (28 - 4 * (px + i))) & 15];
            else     for (int i = 0; i < n; i++) d[i] = pc[(pix >> (4 * (px + i))) & 15];
        } else""", """        if (!fg && !tr) {                             /* BG con paleta opaca: sin mascara de opacidad */
            uint16_t *d = line + x;
            if (!hf) for (int i = 0; i < n; i++) d[i] = pc[(pix >> (28 - 4 * (px + i))) & 15];
            else     for (int i = 0; i < n; i++) d[i] = pc[(pix >> (4 * (px + i))) & 15];
        } else if (!fg) {                             /* BG con color 0 transparente: deja el color de fondo (0x01) */
            if (pix) for (int i = 0; i < n; i++) {
                int c = (pix >> (hf ? 4 * (px + i) : 28 - 4 * (px + i))) & 15;
                if (c) line[x + i] = pc[c];
            }
        } else"""),
("""            if (fg && (vb ? w->temptyB[tile] : w->tempty[tile]) && ((trmask >> pal) & 1)) continue;   /* tile FG vacio */""",
 """            if ((vb ? w->temptyB[tile] : w->tempty[tile]) && ((trmask >> pal) & 1)) continue;   /* tile vacio y transparente */"""),
])

patch(root + "/dc/gpu.c", [
(""" *  - BG en la lista OP; FG y sprites en la lista PT (punch-through, orden de envio con depth ALWAYS y sin escritura de Z).""",
 """ *  - Lista OP: color de fondo (puerto 0x01) por banda y franja de respaldo. Lista PT (punch-through, orden de envio con
 *    depth ALWAYS y sin escritura de Z): BG, sprites de detras, FG, sprites de delante. El BG va en PT porque su color 0
 *    tambien es transparente (deja ver el color de fondo), con los bancos transparentes 16..31 como el FG."""),
("""        gpu_emit_hdr(&hdr_flat); g_cur = -1;
        flat_quad(0, b->y0, WS_W, b->y1, rgb565_to_argb(b->bgc));
        if (b->layers & 1)
            for (int p = 0; p < 16; p++) {
                int n = b->bg_first[p + 1] - b->bg_first[p];
                if (!n) continue;
                g_pt = 0; g_pal = p;
                for (int i = b->bg_first[p]; i < b->bg_first[p + 1]; i++) tile_quad(&sc->quads[i], b->y0, b->y1);
            }
    }""", """        gpu_emit_hdr(&hdr_flat); g_cur = -1;
        flat_quad(0, b->y0, WS_W, b->y1, rgb565_to_argb(b->bgc));
    }"""),
("""        g_ps = b->palset;
        if (b->layers & 4) draw_sprites(sc, b, 0);""", """        g_ps = b->palset;
        if (b->layers & 1)
            for (int p = 0; p < 16; p++) {
                if (b->bg_first[p + 1] == b->bg_first[p]) continue;
                g_pt = 1; g_pal = p;
                for (int i = b->bg_first[p]; i < b->bg_first[p + 1]; i++) tile_quad(&sc->quads[i], b->y0, b->y1);
            }
        if (b->layers & 4) draw_sprites(sc, b, 0);"""),
])
print("ok")
