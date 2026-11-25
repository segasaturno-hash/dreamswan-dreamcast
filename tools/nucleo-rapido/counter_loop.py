"""Bucles de espera con contador (INC/DEC [m1] ; TEST/CMP [m2],imm ; Jcc atras): salto exacto de vueltas enteras."""
import sys
p = sys.argv[1]
s = open(p, encoding='utf-8').read()
def rep(old, new):
    global s
    assert s.count(old) == 1, old[:70]
    s = s.replace(old, new)

rep("""    if (c->ip != w->il_ip || w->side != w->il_side || w->line != w->il_line || c->sr[CS] != w->il_cs) {
        w->il_ip = c->ip; w->il_side = w->side; w->il_line = w->line; w->il_cs = c->sr[CS]; w->il_armed = 0;
        return;
    }
    uint16_t f = getf(w, c);
    if (w->il_armed && f == w->il_f) {
        int same = 1;
        for (int i = 0; i < 8; i++) same &= c->r[i] == w->il_r[i];
        for (int i = 0; i < 4; i++) same &= c->sr[i] == w->il_sr[i];
        int p = w->il_cyc - c->cyc;
        if (same && p > 0 && c->cyc > p) c->cyc -= ((c->cyc - 1) / p) * p;
    }
    w->il_f = f;""", """    uint32_t ds = w->side - w->il_side;               /* escrituras desde la vuelta anterior (2 = un INC de 16 bits) */
    if (c->ip != w->il_ip || ds > 2 || w->line != w->il_line || c->sr[CS] != w->il_cs) {
        w->il_ip = c->ip; w->il_side = w->side; w->il_line = w->line; w->il_cs = c->sr[CS]; w->il_armed = 0;
        return;
    }
    uint16_t f = getf(w, c);
    if (w->il_armed && f == w->il_f) {
        int same = 1;
        for (int i = 0; i < 8; i++) same &= c->r[i] == w->il_r[i];
        for (int i = 0; i < 4; i++) same &= c->sr[i] == w->il_sr[i];
        int p = w->il_cyc - c->cyc;
        if (same && p > 0 && c->cyc > p) {
            if (!ds) c->cyc -= ((c->cyc - 1) / p) * p;     /* bucle sin efectos: periodico */
            else counter_loop(w, c, (int)ds, p);         /* solo escribe un contador: si el patron encaja, tambien */
        }
    }
    w->il_side = w->side;
    w->il_f = f;""")

rep("""/* Bucle de espera (exacto):""", """/* Bucle de espera con contador, tipico para sembrar numeros aleatorios mientras se espera al vblank (Riviera):
 *     INC/DEC word|byte [d1]      (FF/FE con modrm 06, direccion fija, prefijo de segmento opcional)
 *     TEST|CMP byte|word [d2],imm (F6/0, F7/0, 80/7, 81/7, 83/7, direccion fija)
 *     Jcc al principio del bucle
 * Con registros y flags iguales en dos vueltas seguidas y solo ds bytes escritos (los del contador), cada vuelta es
 * identica salvo por el contador: TEST/CMP pisan los seis flags que deja INC y [d2] no se solapa con el contador, asi
 * que este no influye en nada. Se descuentan las vueltas enteras que caben en la linea y se suman al contador: mismo
 * estado que ejecutandolas (las IRQ y el DMA solo actuan entre lineas). */
AI void counter_loop(ws_t *w, cpu_t *c, int ds, int p) {
    const uint32_t cs4 = (uint32_t)c->sr[CS] << 4;
    const uint16_t ip = c->ip;
#define CB(i) rd8(w, (cs4 + (uint16_t)(ip + (i))) & 0xFFFFF)
    int i = 0, seg1 = DS, seg2 = DS, b = CB(0);
    switch (b) { case 0x26: seg1 = ES; break; case 0x2E: seg1 = CS; break; case 0x36: seg1 = SS; break; case 0x3E: seg1 = DS; break; default: i = -1; }
    i++;
    b = CB(i);
    if (b != 0xFF && b != 0xFE) return;
    int w1 = b == 0xFF ? 2 : 1;
    int m = CB(i + 1);
    if ((m & 0xC7) != 0x06 || ((m >> 3) & 7) > 1) return;
    int dec = (m >> 3) & 7;
    uint16_t d1 = (uint16_t)(CB(i + 2) | (CB(i + 3) << 8));
    i += 4;
    if (ds != w1 || (w1 == 2 && d1 == 0xFFFF)) return;
    b = CB(i);
    switch (b) { case 0x26: seg2 = ES; i++; break; case 0x2E: seg2 = CS; i++; break; case 0x36: seg2 = SS; i++; break; case 0x3E: seg2 = DS; i++; break; default: break; }
    int op2 = CB(i), m2 = CB(i + 1), r2 = (m2 >> 3) & 7, w2, imm;
    if ((m2 & 0xC7) != 0x06) return;
    switch (op2) {
    case 0xF6: if (r2) return; w2 = 1; imm = 1; break;
    case 0xF7: if (r2) return; w2 = 2; imm = 2; break;
    case 0x80: if (r2 != 7) return; w2 = 1; imm = 1; break;
    case 0x81: if (r2 != 7) return; w2 = 2; imm = 2; break;
    case 0x83: if (r2 != 7) return; w2 = 2; imm = 1; break;
    default: return;
    }
    uint16_t d2 = (uint16_t)(CB(i + 2) | (CB(i + 3) << 8));
    i += 4 + imm;
    int jcc = CB(i);
    if ((jcc & 0xF0) != 0x70 || (uint16_t)(ip + i + 2 + (int8_t)CB(i + 1)) != ip) return;
#undef CB
    /* direcciones lineales de 20 bits; el contador no puede tocar lo que se compara */
    uint32_t a1 = (((uint32_t)c->sr[seg1] << 4) + d1) & 0xFFFFF, a2 = (((uint32_t)c->sr[seg2] << 4) + d2) & 0xFFFFF;
    if (w2 == 2 && d2 == 0xFFFF) return;
    if (a1 < a2 + (uint32_t)w2 && a2 < a1 + (uint32_t)w1) return;
    if ((a1 & 0xFFFF) + (uint32_t)w1 > 0x10000) return;           /* contador partido entre dos bancos */
    int k = (c->cyc - 1) / p;
    if (k <= 0) return;
    uint32_t sg = (a1 >> 16) & 15;
    if (sg < 2) {                                                 /* RAM o SRAM (en ROM las escrituras no hacen nada) */
        uint8_t *q = w->segp[sg] + (a1 & 0xFFFF);
        uint32_t v = w1 == 2 ? (uint32_t)(q[0] | (q[1] << 8)) : q[0];
        v = dec ? v - (uint32_t)k : v + (uint32_t)k;
        q[0] = v & 0xFF;
        if (w1 == 2) q[1] = (v >> 8) & 0xFF;
        uint8_t mk = (uint8_t)(!sg * 3);
        w->dpage[(a1 >> 8) & 255] |= mk;
        w->dpage[((a1 + w1 - 1) >> 8) & 255] |= mk;
    }
    w->side += (uint32_t)(k * ds);
    c->cyc -= k * p;
}

/* Bucle de espera (exacto):""")
open(p, 'w', encoding='utf-8').write(s)
print("ok")
