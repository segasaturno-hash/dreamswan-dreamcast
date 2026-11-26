"""Contador de escrituras en la memoria de partida (SRAM del cartucho y EEPROM interna/cartucho) para el guardado en VMU."""
import sys
root = sys.argv[1]
def patch(path, pairs):
    s = open(path, encoding='utf-8').read()
    for old, new in pairs:
        assert s.count(old) == 1, (path, old[:70], s.count(old))
        s = s.replace(old, new)
    open(path, 'w', encoding='utf-8').write(s)

patch(root + "/core/ws.c", [
("""    uint32_t side;                /* contador de efectos""",
 """    uint32_t save_wr;             /* escrituras en SRAM/EEPROM (partida): el frontend guarda en la VMU cuando cambia */
    uint32_t side;                /* contador de efectos"""),
# wr8: segmento 1 = SRAM
("""    if (s < 2) {
        w->segp[s][a & 0xFFFF] = v;""", """    if (s < 2) {
        w->save_wr += s;                                  /* segmento 1 = SRAM del cartucho */
        w->segp[s][a & 0xFFFF] = v;"""),
("""        if (s < 2) {
            uint8_t *p = w->segp[s] + (a & 0xFFFF);
            p[0] = v & 0xFF; p[1] = v >> 8;""", """        if (s < 2) {
            uint8_t *p = w->segp[s] + (a & 0xFFFF);
            w->save_wr += s;
            p[0] = v & 0xFF; p[1] = v >> 8;"""),
("""    if (sg < 2) {                                                 /* RAM o SRAM (en ROM las escrituras no hacen nada) */""",
 """    if (sg < 2) {                                                 /* RAM o SRAM (en ROM las escrituras no hacen nada) */
        w->save_wr += sg;"""),
# EEPROM interna y de cartucho
("""static void ie_ctl(ws_t *w, uint8_t v) {""", """static void ie_ctl(ws_t *w, uint8_t v) {
    if (v & 0x60) w->save_wr++;                           /* escritura o borrado de la EEPROM interna */"""),
("""    int words = w->ceep_bytes / 2;
    if (v & 0x10) {                                   /* READ */""", """    int words = w->ceep_bytes / 2;
    if (v & 0x60) w->save_wr++;                           /* escritura/borrado en la EEPROM del cartucho */
    if (v & 0x10) {                                   /* READ */"""),
("""uint8_t *ws_ieeprom(ws_t *w, size_t *size) { *size = (size_t)w->ieep_bytes; return w->ieep; }""",
 """uint8_t *ws_ieeprom(ws_t *w, size_t *size) { *size = (size_t)w->ieep_bytes; return w->ieep; }
uint32_t ws_save_counter(const ws_t *w) { return w->save_wr; }"""),
])
patch(root + "/core/ws.h", [
("""uint8_t *ws_ieeprom(ws_t *w, size_t *size);""", """uint8_t *ws_ieeprom(ws_t *w, size_t *size);
/* Cambia cada vez que el juego escribe en su memoria de partida (SRAM, EEPROM del cartucho o EEPROM interna). */
uint32_t ws_save_counter(const ws_t *w);"""),
])
print("ok")
