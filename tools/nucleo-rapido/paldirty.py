"""refresh_pal en color: solo compara los 512 bytes de paleta si se ha escrito en las paginas 0xFE/0xFF (bit2 de dpage)."""
import sys
p = sys.argv[1]
s = open(p, encoding='utf-8').read()
def rep(old, new, n=1):
    global s
    assert s.count(old) == n, (old[:70], s.count(old))
    s = s.replace(old, new)
rep("w->dpage[(a >> 8) & 255] |= (uint8_t)(!s * 3);   /* bit0: tiles, bit1: mapas/OAM */",
    "w->dpage[(a >> 8) & 255] |= (uint8_t)(!s * 7);   /* bit0: tiles, bit1: mapas/OAM, bit2: paleta (0xFE00-0xFFFF) */")
rep("uint8_t m = (uint8_t)(!s * 3);", "uint8_t m = (uint8_t)(!s * 7);")
rep("uint8_t mk = (uint8_t)(!sg * 3);", "uint8_t mk = (uint8_t)(!sg * 7);")
rep("""        const uint8_t *p = w->iram + 0xFE00;
        if (w->pvalid == 2 && !memcmp(p, w->pshadow, 512)) return 0;""",
"""        const uint8_t *p = w->iram + 0xFE00;
        /* sin escrituras en las paginas de paleta desde la ultima vez, no puede haber cambiado (ahorra comparar
         * 512 bytes en cada linea); ws_reset pone pvalid = 0 */
        if (w->pvalid == 2 && !((w->dpage[0xFE] | w->dpage[0xFF]) & 4)) return 0;
        w->dpage[0xFE] &= ~4; w->dpage[0xFF] &= ~4;
        if (w->pvalid == 2 && !memcmp(p, w->pshadow, 512)) return 0;""")
open(p, 'w', encoding='utf-8').write(s)
print("ok")
