"""La tabla de sprites se copia a memoria interna en la linea 142 y el frame siguiente se dibuja con esa copia
(como Mednafen). Antes se leia en directo: si el juego movia sprites mientras se dibujaba, salian piezas sueltas."""
import sys
p = sys.argv[1]
s = open(p, encoding='utf-8').read()
def rep(old, new, n=1):
    global s
    assert s.count(old) == n, (old[:70], s.count(old))
    s = s.replace(old, new)

rep("""    uint8_t mdirty;               /* capas cuyo mapa/OAM se ha escrito desde la ultima banda (bit0 BG, bit1 FG, bit2 OAM) */""",
"""    uint8_t mdirty;               /* capas cuyo mapa se ha escrito desde la ultima banda (bit0 BG, bit1 FG) */
    /* Copia interna de la tabla de sprites (como el hardware: se toma en la linea 142 y se usa para dibujar despues).
     * Dos copias: las bandas de la escena guardan cual estaba vigente al abrirse. */
    uint8_t spr_lat[2][512];
    uint8_t spr_lat_n[2], spr_cur, spr_newlatch;""")

rep("""        uint8_t scx[2], scy[2], first, count;""", """        uint8_t scx[2], scy[2], first, count;
        uint8_t sprset;          /* copia de la tabla de sprites (spr_lat) vigente en la banda */""")

# copia en la linea 142
rep("""static void run_line(ws_t *w, int l) {
    w->line = l;""", """/* Linea 142: el hardware copia la tabla de sprites (entradas first..first+count-1 de la tabla en 0x04) */
static void spr_latch(ws_t *w) {
    int n = w->io[0x06], first = w->io[0x05] & 127, c = w->spr_cur ^ 1;
    if (n > 128) n = 128;
    const uint8_t *oam = w->iram + ((w->io[0x04] & 0x3F) << 9);
    for (int i = 0; i < n; i++) memcpy(&w->spr_lat[c][i * 4], oam + ((first + i) & 127) * 4, 4);
    w->spr_lat_n[c] = (uint8_t)n;
    w->spr_cur = (uint8_t)c;
    w->spr_newlatch = 1;
}

static void run_line(ws_t *w, int l) {
    w->line = l;
    if (l == 142) spr_latch(w);""")

# render por software
rep("""    const uint8_t *oam = w->iram + ((w->io[0x04] & 0x3F) << 9);
    int first = w->io[0x05] & 127, n = w->io[0x06];
    if (n > 128) n = 128;
    /* ventana de sprites""", """    const uint8_t *tab = w->spr_lat[w->spr_cur];      /* copia tomada en la linea 142 */
    int n = w->spr_lat_n[w->spr_cur];
    /* ventana de sprites""")
rep("""        const uint8_t *s = oam + ((first + i) & 127) * 4;
        int ry = (y - s[2]) & 255;""", """        const uint8_t *s = tab + i * 4;
        int ry = (y - s[2]) & 255;""")

# escena: la banda recuerda la copia; las escrituras a OAM ya no parten bandas
rep("""    s->first = w->io[0x05] & 127; s->count = w->io[0x06] > 128 ? 128 : w->io[0x06];""",
    """    s->first = w->io[0x05] & 127; s->count = w->io[0x06] > 128 ? 128 : w->io[0x06];
    s->sprset = w->spr_cur;""")
rep("""        for (int i = s->count - 1; i >= 0; i--) {
            const uint8_t *sp = w->bsnap[s->ref[2]].oam + ((s->first + i) & 127) * 4;""",
"""        const uint8_t *tab = w->spr_lat[s->sprset];
        for (int i = w->spr_lat_n[s->sprset] - 1; i >= 0; i--) {
            const uint8_t *sp = tab + i * 4;""")
rep("""        for (int k = 0; k < 3; k++) {
            s->ref[k] = -1;""", """        s->ref[2] = -1;                                   /* la OAM ya no se copia por banda: se usa spr_lat */
        for (int k = 0; k < 2; k++) {
            s->ref[k] = -1;""")
rep("""    for (int k = 0; k < 3; k++) {
        if (k == 0 && (d & 1))""", """    for (int k = 0; k < 2; k++) {
        if (k == 0 && (d & 1))""")
rep("""        else if (k == 2 && (d & 4)) { p = ((w->io[0x04] & 0x3F) << 9) >> 8; n = 2; }
""", "")
rep("""static const uint8_t sig_ports[20] = { 0x00, 0x01, 0x04, 0x05, 0x06, 0x07, 0x10, 0x11, 0x12, 0x13, 0x14, 0x60,
                                        0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F };   /* ventanas: cambian la banda */""",
"""/* puertos 0x04-0x06 (tabla de sprites) fuera: solo cuentan al copiarse en la linea 142 (spr_newlatch parte la banda) */
static const uint8_t sig_ports[17] = { 0x00, 0x01, 0x07, 0x10, 0x11, 0x12, 0x13, 0x14, 0x60,
                                        0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F };   /* ventanas: cambian la banda */""")
rep("""    for (int i = 0; i < 20; i++)
        if (w->sig[i] != w->io[sig_ports[i]])""", """    for (int i = 0; i < (int)sizeof sig_ports; i++)
        if (w->sig[i] != w->io[sig_ports[i]])""")
rep("""        int ch = sig_changed(w);
        ch |= map_dirty(w);""", """        int ch = sig_changed(w);
        ch |= map_dirty(w);
        ch |= w->spr_newlatch;                      /* copia nueva de la tabla de sprites (linea 142) */
        w->spr_newlatch = 0;""")
rep("""        w->mdirty = 7;                              /* la primera banda del frame siempre copia */""",
    """        w->mdirty = 7;                              /* la primera banda del frame siempre copia */
        w->spr_newlatch = 0;""")
rep("""    memset(&w->c, 0, sizeof w->c);""", """    memset(&w->c, 0, sizeof w->c);
    w->spr_lat_n[0] = w->spr_lat_n[1] = 0; w->spr_cur = 0; w->spr_newlatch = 0;""")
open(p, 'w', encoding='utf-8').write(s)
print("ok")
