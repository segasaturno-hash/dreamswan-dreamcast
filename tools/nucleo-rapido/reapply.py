"""Cambios manuales del nucleo rapido, aplicados tras cpu_local.py y no_r8p.py sobre core/ws.c de 6a26b13."""
import sys
p = sys.argv[1]
s = open(p, encoding='utf-8').read()

def rep(old, new, count=1):
    global s
    n = s.count(old)
    assert n == count, (n, old[:80])
    s = s.replace(old, new)

# --- 1. variables locales que se llamaban c ---
rep("""    uint32_t c = (op == 2 || op == 3) ? c->cf : 0;
    switch (op) {
    case 0: case 2:
        r = a + b + c;""", """    uint32_t cin = (op == 2 || op == 3) ? c->cf : 0;
    switch (op) {
    case 0: case 2:
        r = a + b + cin;""")
rep("""        r = a - b - c;
        c->cf = a < b + c; c->af""", """        r = a - b - cin;
        c->cf = a < b + cin; c->af""")
rep("orig = v, c;\n", "orig = v, k;\n")
rep("case 0: c = (v & sign) != 0; v = ((v << 1) | c) & mask; c->cf = c; break;",
    "case 0: k = (v & sign) != 0; v = ((v << 1) | k) & mask; c->cf = k; break;")
rep("case 1: c = v & 1; v = (v >> 1) | (c ? sign : 0); c->cf = c; break;",
    "case 1: k = v & 1; v = (v >> 1) | (k ? sign : 0); c->cf = k; break;")
rep("case 2: c = (v & sign) != 0; v = ((v << 1) | c->cf) & mask; c->cf = c; break;",
    "case 2: k = (v & sign) != 0; v = ((v << 1) | c->cf) & mask; c->cf = k; break;")
rep("case 3: c = v & 1; v = (v >> 1) | (c->cf ? sign : 0); c->cf = c; break;",
    "case 3: k = v & 1; v = (v >> 1) | (c->cf ? sign : 0); c->cf = k; break;")
rep("""AI int cond(ws_t *w, cpu_t *c, int c) {
    int r;
    switch (c >> 1) {""", """AI int cond(ws_t *w, cpu_t *c, int cc) {
    int r;
    (void)w;
    switch (cc >> 1) {""")
rep("    return (c & 1) ? !r : r;", "    return (cc & 1) ? !r : r;")
rep("int c = c->cf; c->r[op & 7] = alu(w, c, 0, c->r[op & 7], 1, 1); c->cf = c; break; }",
    "int k = c->cf; c->r[op & 7] = alu(w, c, 0, c->r[op & 7], 1, 1); c->cf = k; break; }")
rep("int c = c->cf; c->r[op & 7] = alu(w, c, 5, c->r[op & 7], 1, 1); c->cf = c; break; }",
    "int k = c->cf; c->r[op & 7] = alu(w, c, 5, c->r[op & 7], 1, 1); c->cf = k; break; }")
rep("""uint32_t v = rm_get(w, c, 0); int c = c->cf;
        if (c->reg == 0) rm_set(w, c, 0, alu(w, c, 0, v, 1, 0)); else rm_set(w, c, 0, alu(w, c, 5, v, 1, 0));
        c->cf = c; break; }""", """uint32_t v = rm_get(w, c, 0); int k = c->cf;
        if (c->reg == 0) rm_set(w, c, 0, alu(w, c, 0, v, 1, 0)); else rm_set(w, c, 0, alu(w, c, 5, v, 1, 0));
        c->cf = k; break; }""")
rep("int c = c->cf; rm_set(w, c, 1, alu(w, c, 0, v, 1, 1)); c->cf = c; break; }",
    "int k = c->cf; rm_set(w, c, 1, alu(w, c, 0, v, 1, 1)); c->cf = k; break; }")
rep("int c = c->cf; rm_set(w, c, 1, alu(w, c, 5, v, 1, 1)); c->cf = c; break; }",
    "int k = c->cf; rm_set(w, c, 1, alu(w, c, 5, v, 1, 1)); c->cf = k; break; }")

# --- 1b. reset, API de test, avisos ---
rep("""    memset(w->sr, 0, sizeof w->sr);
    memset(w->r, 0, sizeof w->r);
    w->sr[CS] = 0xFFFF; w->ip = 0;
    w->cf = w->pf = w->af = w->zf = w->sf = w->of = w->df = w->iff = w->tf = 0;
    w->halted = 0; w->cyc = 0; w->line = 0; w->irq_status = 0;""", """    memset(&w->c, 0, sizeof w->c);
    w->c.sr[CS] = 0xFFFF; w->c.ip = 0;
    w->cyc_debt = 0; w->line = 0; w->irq_status = 0;""")
rep("uint16_t ws_reg(const ws_t *w, int i) { return w->r[i]; }", "uint16_t ws_reg(const ws_t *w, int i) { return w->c.r[i]; }")
rep("uint16_t ws_flags(const ws_t *w) { return 0xF002 | w->cf | (w->pf << 2) | (w->af << 4) | (w->zf << 6) | (w->sf << 7) | (w->tf << 8) | (w->iff << 9) | (w->df << 10) | (w->of << 11); }",
    "uint16_t ws_flags(const ws_t *w) { cpu_t cc = w->c; return getf((ws_t *)w, &cc); }")
rep("""void ws_test_run(ws_t *w, const uint8_t *code, int n, uint16_t regs[8], uint16_t *flags) {
    for (int i = 0; i < n; i++) w->iram[0x100 + i] = code[i];
    for (int i = 0; i < 8; i++) w->r[i] = regs[i];
    for (int i = 0; i < 4; i++) w->sr[i] = 0;
    w->ip = 0x100; w->halted = 0; w->cyc = 0;
    setf(w, *flags);
    cpu_step(w);
    for (int i = 0; i < 8; i++) regs[i] = w->r[i];
    *flags = getf(w);""", """void ws_test_run(ws_t *w, const uint8_t *code, int n, uint16_t regs[8], uint16_t *flags) {
    cpu_t cc, *c = &cc;
    for (int i = 0; i < n; i++) w->iram[0x100 + i] = code[i];
    cc = w->c;
    for (int i = 0; i < 8; i++) c->r[i] = regs[i];
    for (int i = 0; i < 4; i++) c->sr[i] = 0;
    c->ip = 0x100; c->halted = 0; c->cyc = 0;
    setf(w, c, *flags);
    cpu_step(w, c);
    for (int i = 0; i < 8; i++) regs[i] = c->r[i];
    *flags = getf(w, c);
    w->c = cc;""")
rep("#define AI static inline __attribute__((always_inline))",
    "#define AI static inline __attribute__((always_inline))\n#pragma GCC diagnostic ignored \"-Wunused-parameter\"   /* las funciones de la CPU reciben (w, c) aunque no usen los dos */")

# --- 3. chk: IRQ/HLT/GDMA solo tras OUT, STI, POPF, IRET, HLT ---
rep("    uint8_t halted;\n", "    uint8_t halted;\n    uint8_t chk;                  /* 1 = revisar IRQ/HLT/ciclos de GDMA antes de la siguiente instruccion (tras OUT, STI, POPF, IRET, HLT) */\n")
rep("    case 0x9D: setf(w, c, pop(w, c)); break;", "    case 0x9D: setf(w, c, pop(w, c)); c->chk = 1; break;")
rep("    case 0xCF: c->ip = pop(w, c); c->sr[CS] = pop(w, c); setf(w, c, pop(w, c)); c->cyc -= 4; break;",
    "    case 0xCF: c->ip = pop(w, c); c->sr[CS] = pop(w, c); setf(w, c, pop(w, c)); c->cyc -= 4; c->chk = 1; break;")
rep("    case 0xE6: ws_out(w, fetch8(w, c), c->r[AX] & 0xFF); break;",
    "    case 0xE6: ws_out(w, fetch8(w, c), c->r[AX] & 0xFF); c->chk = 1; break;")
rep("ws_out(w, p, c->r[AX] & 0xFF); ws_out(w, p + 1, c->r[AX] >> 8); break; }",
    "ws_out(w, p, c->r[AX] & 0xFF); ws_out(w, p + 1, c->r[AX] >> 8); c->chk = 1; break; }", 2)
rep("    case 0xEE: ws_out(w, c->r[DX] & 0xFF, c->r[AX] & 0xFF); break;",
    "    case 0xEE: ws_out(w, c->r[DX] & 0xFF, c->r[AX] & 0xFF); c->chk = 1; break;")
rep("    case 0xF4: c->halted = 1; break;", "    case 0xF4: c->halted = 1; c->chk = 1; break;")
rep("    case 0xFB: c->iff = 1; break;", "    case 0xFB: c->iff = 1; c->chk = 1; break;")
rep("""    PT(p0);
    w->cyc += LINE_CYCLES;
    while (w->cyc > 0) {
        uint8_t pend = w->irq_status & w->io[0xB2];
        if (pend && w->iff) {
            int bit = 7;
            while (!(pend & (1 << bit))) bit--;
            w->halted = 0;
            int_call(w, (w->io[0xB0] & 0xF8) + bit);
            w->cyc -= 20;
        }
        if (w->halted) { w->cyc = 0; break; }
        cpu_step(w);
    }
    PT(p1);""", """    PT(p0);
    cpu_line(w);
    PT(p1);""")
rep("static void run_line(ws_t *w, int l) {", """/* La CPU durante una linea. El estado se copia a una variable local (cc) y vuelve a w->c al final: dentro del bucle
 * todo el interprete esta inlineado y nada recibe &cc, asi gcc puede tenerlo en registros/pila sin releerlo. */
static void __attribute__((noinline)) cpu_line(ws_t *w) {
    cpu_t cc = w->c, *c = &cc;
    c->cyc += LINE_CYCLES;
    c->chk = 1;
    for (;;) {
        /* IRQ, HLT y ciclos de GDMA solo pueden cambiar con OUT/STI/POPF/IRET/HLT (que ponen chk) o entre lineas:
         * mismo orden que comprobandolo antes de cada instruccion, sin pagarlo en todas. */
        if (__builtin_expect(c->chk, 0)) {
            c->chk = 0;
            c->cyc -= w->cyc_debt; w->cyc_debt = 0;               /* GDMA lanzado por un OUT */
            if (c->cyc <= 0) break;
            uint8_t pend = w->irq_status & w->io[0xB2];
            if (pend && c->iff) {
                int bit = 7;
                while (!(pend & (1 << bit))) bit--;
                c->halted = 0;
                int_call(w, c, (w->io[0xB0] & 0xF8) + bit);
                c->cyc -= 20;
            }
            if (c->halted) { c->cyc = 0; break; }
        } else if (c->cyc <= 0) break;
        cpu_step(w, c);
    }
    w->c = cc;
}

static void run_line(ws_t *w, int l) {""")

# --- 2+5. idle_check en dos fases, sin memcmp/memcpy ---
rep("""    uint16_t f = getf(w, c);
    if (c->ip == w->il_ip && c->sr[CS] == w->il_cs && w->side == w->il_side && w->line == w->il_line &&
        f == w->il_f && !memcmp(c->r, w->il_r, sizeof c->r) && !memcmp(c->sr, w->il_sr, sizeof c->sr)) {
        int p = w->il_cyc - c->cyc;
        if (p > 0 && c->cyc > p) c->cyc -= ((c->cyc - 1) / p) * p;
    }
    w->il_ip = c->ip; w->il_cs = c->sr[CS]; w->il_side = w->side; w->il_line = w->line; w->il_f = f;
    memcpy(w->il_r, c->r, sizeof c->r); memcpy(w->il_sr, c->sr, sizeof c->sr);
    w->il_cyc = c->cyc;""", """    /* Fase barata: si cambia el destino, hubo efectos o cambio de linea, solo se apunta y se desarma. La instantanea
     * completa se toma al repetir sin efectos y se compara en la vuelta siguiente: el atajo llega una vuelta mas tarde
     * que comparando siempre, pero como descuenta vueltas enteras la ejecucion resultante es la misma.
     * (Comparaciones campo a campo: memcmp/memcpy tomarian la direccion del cpu_t local.) */
    if (c->ip != w->il_ip || w->side != w->il_side || w->line != w->il_line || c->sr[CS] != w->il_cs) {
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
    w->il_f = f;
    for (int i = 0; i < 8; i++) w->il_r[i] = c->r[i];
    for (int i = 0; i < 4; i++) w->il_sr[i] = c->sr[i];
    w->il_cyc = c->cyc;
    w->il_armed = 1;""")
rep("    uint16_t il_r[8], il_sr[4], il_f;\n", "    uint16_t il_r[8], il_sr[4], il_f;\n    uint8_t il_armed;             /* la instantanea completa es de la vuelta anterior */\n")

# --- 4. ALU con operacion y ancho constantes ---
rep("""    if (opclass[op] & 2) {                            /* ALU r/m,reg / reg,r/m / acc,imm (0x00-0x3F, formas 0-5) */
        int a = (op >> 3) & 7, form = op & 7;
        uint32_t x, y, r;
        switch (form) {
        case 0: case 1: modrm(w, c); x = rm_get(w, c, form); y = reg_get(w, c, form);
            r = alu(w, c, a, x, y, form); if (a != 7) rm_set(w, c, form, r); break;
        case 2: case 3: modrm(w, c); x = reg_get(w, c, form - 2); y = rm_get(w, c, form - 2);
            r = alu(w, c, a, x, y, form - 2); if (a != 7) reg_set(w, c, form - 2, r); break;
        case 4: x = c->r[AX] & 0xFF; r = alu(w, c, a, x, fetch8(w, c), 0);
            if (a != 7) set8(c, 0, r);
            break;
        default: r = alu(w, c, a, c->r[AX], fetch16(w, c), 1); if (a != 7) c->r[AX] = r; break;
        }
        return;
    }

    switch (op) {""", """    /* Grupo ALU 0x00-0x3F (formas 0-5): un caso por opcode con la operacion y el ancho constantes, asi alu() se
     * reduce a lo justo (sin switch interno ni calculo de acarreo de entrada donde no hace falta). */
#define ALU_CASES(A) \\
    case (A) * 8 + 0: { modrm(w, c); uint32_t r = alu(w, c, A, rm_get(w, c, 0), reg_get(w, c, 0), 0); if ((A) != 7) rm_set(w, c, 0, r); break; } \\
    case (A) * 8 + 1: { modrm(w, c); uint32_t r = alu(w, c, A, rm_get(w, c, 1), reg_get(w, c, 1), 1); if ((A) != 7) rm_set(w, c, 1, r); break; } \\
    case (A) * 8 + 2: { modrm(w, c); uint32_t r = alu(w, c, A, reg_get(w, c, 0), rm_get(w, c, 0), 0); if ((A) != 7) reg_set(w, c, 0, r); break; } \\
    case (A) * 8 + 3: { modrm(w, c); uint32_t r = alu(w, c, A, reg_get(w, c, 1), rm_get(w, c, 1), 1); if ((A) != 7) reg_set(w, c, 1, r); break; } \\
    case (A) * 8 + 4: { uint32_t r = alu(w, c, A, c->r[AX] & 0xFF, fetch8(w, c), 0); if ((A) != 7) set8(c, 0, r); break; } \\
    case (A) * 8 + 5: { uint32_t r = alu(w, c, A, c->r[AX], fetch16(w, c), 1); if ((A) != 7) c->r[AX] = (uint16_t)r; break; }
/* operacion de ALU elegida en ejecucion (grupo 0x80-0x83: campo reg del modrm) -> 8 llamadas con operacion constante */
#define ALU_DYN(OPV, X, Y, WIDE, R) do { switch (OPV) { \\
    case 0: R = alu(w, c, 0, X, Y, WIDE); break; case 1: R = alu(w, c, 1, X, Y, WIDE); break; \\
    case 2: R = alu(w, c, 2, X, Y, WIDE); break; case 3: R = alu(w, c, 3, X, Y, WIDE); break; \\
    case 4: R = alu(w, c, 4, X, Y, WIDE); break; case 5: R = alu(w, c, 5, X, Y, WIDE); break; \\
    case 6: R = alu(w, c, 6, X, Y, WIDE); break; default: R = alu(w, c, 7, X, Y, WIDE); break; } } while (0)

    switch (op) {
    ALU_CASES(0) ALU_CASES(1) ALU_CASES(2) ALU_CASES(3) ALU_CASES(4) ALU_CASES(5) ALU_CASES(6) ALU_CASES(7)""")
rep("""    case 0x80: case 0x81: case 0x82: case 0x83: {
        int wide = op & 1; modrm(w, c);
        uint32_t x = rm_get(w, c, wide), y;
        if (op == 0x81) y = fetch16(w, c);
        else if (op == 0x83) y = (uint16_t)(int16_t)(int8_t)fetch8(w, c);
        else y = fetch8(w, c);
        uint32_t r = alu(w, c, c->reg, x, wide ? y : (y & 0xFF), wide);
        if (c->reg != 7) rm_set(w, c, wide, r);
        break; }
    case 0x84: case 0x85: { int wide = op & 1; modrm(w, c); alu(w, c, 4, rm_get(w, c, wide), reg_get(w, c, wide), wide); break; }
    case 0x86: case 0x87: { int wide = op & 1; modrm(w, c); uint32_t a = rm_get(w, c, wide), b = reg_get(w, c, wide);
        rm_set(w, c, wide, b); reg_set(w, c, wide, a); break; }
    case 0x88: case 0x89: { int wide = op & 1; modrm(w, c); rm_set(w, c, wide, reg_get(w, c, wide)); break; }
    case 0x8A: case 0x8B: { int wide = op & 1; modrm(w, c); reg_set(w, c, wide, rm_get(w, c, wide)); break; }""",
"""    case 0x80: case 0x82: { modrm(w, c); uint32_t x = rm_get(w, c, 0), y = fetch8(w, c), r;
        ALU_DYN(c->reg, x, y, 0, r); if (c->reg != 7) rm_set(w, c, 0, r); break; }
    case 0x81: { modrm(w, c); uint32_t x = rm_get(w, c, 1), y = fetch16(w, c), r;
        ALU_DYN(c->reg, x, y, 1, r); if (c->reg != 7) rm_set(w, c, 1, r); break; }
    case 0x83: { modrm(w, c); uint32_t x = rm_get(w, c, 1), y = (uint16_t)(int16_t)(int8_t)fetch8(w, c), r;
        ALU_DYN(c->reg, x, y, 1, r); if (c->reg != 7) rm_set(w, c, 1, r); break; }
    /* ancho constante en los mov y test mas usados (un caso por opcode) */
    case 0x84: { modrm(w, c); alu(w, c, 4, rm_get(w, c, 0), reg_get(w, c, 0), 0); break; }
    case 0x85: { modrm(w, c); alu(w, c, 4, rm_get(w, c, 1), reg_get(w, c, 1), 1); break; }
    case 0x86: case 0x87: { int wide = op & 1; modrm(w, c); uint32_t a = rm_get(w, c, wide), b = reg_get(w, c, wide);
        rm_set(w, c, wide, b); reg_set(w, c, wide, a); break; }
    case 0x88: { modrm(w, c); rm_set(w, c, 0, reg_get(w, c, 0)); break; }
    case 0x89: { modrm(w, c); rm_set(w, c, 1, reg_get(w, c, 1)); break; }
    case 0x8A: { modrm(w, c); reg_set(w, c, 0, rm_get(w, c, 0)); break; }
    case 0x8B: { modrm(w, c); reg_set(w, c, 1, rm_get(w, c, 1)); break; }""")

# --- 7. 16 bits de un tiron, saltos condicionales y desplazamientos con operacion constante ---
rep("""AI uint16_t rd16s(ws_t *w, cpu_t *c, int seg, uint16_t off) {
    return rd8(w, phys(w, c, seg, off)) | (rd8(w, phys(w, c, seg, (uint16_t)(off + 1))) << 8);
}
AI void wr16s(ws_t *w, cpu_t *c, int seg, uint16_t off, uint16_t v) {
    wr8(w, phys(w, c, seg, off), v & 0xFF);
    wr8(w, phys(w, c, seg, (uint16_t)(off + 1)), v >> 8);
}""", """/* 16 bits: si ni el desplazamiento ni la direccion lineal estan en el ultimo byte (segmento o banco de 64 KB), los dos
 * bytes estan seguidos en el mismo bloque y se acceden con un solo calculo de direccion. Si no, byte a byte como antes. */
AI uint16_t rd16s(ws_t *w, cpu_t *c, int seg, uint16_t off) {
    uint32_t a = phys(w, c, seg, off);
    if (__builtin_expect(off != 0xFFFF && (a & 0xFFFF) != 0xFFFF, 1)) {
        const uint8_t *p = w->segp[(a >> 16) & 15] + (a & 0xFFFF);
        return (uint16_t)(p[0] | (p[1] << 8));
    }
    return rd8(w, a) | (rd8(w, phys(w, c, seg, (uint16_t)(off + 1))) << 8);
}
AI void wr16s(ws_t *w, cpu_t *c, int seg, uint16_t off, uint16_t v) {
    uint32_t a = phys(w, c, seg, off);
    if (__builtin_expect(off != 0xFFFF && (a & 0xFFFF) != 0xFFFF, 1)) {
        uint32_t s = (a >> 16) & 15;
        w->side += 2;                                    /* igual que dos wr8 */
        if (s < 2) {
            uint8_t *p = w->segp[s] + (a & 0xFFFF);
            p[0] = v & 0xFF; p[1] = v >> 8;
            uint8_t m = (uint8_t)(!s * 3);
            w->dpage[(a >> 8) & 255] |= m;
            w->dpage[((a + 1) >> 8) & 255] |= m;
        }
        return;
    }
    wr8(w, a, v & 0xFF);
    wr8(w, phys(w, c, seg, (uint16_t)(off + 1)), v >> 8);
}""")
rep("""    case 0x70: case 0x71: case 0x72: case 0x73: case 0x74: case 0x75: case 0x76: case 0x77:
    case 0x78: case 0x79: case 0x7A: case 0x7B: case 0x7C: case 0x7D: case 0x7E: case 0x7F: {
        int8_t d = fetch8(w, c); if (cond(w, c, op & 15)) { c->ip += d; c->cyc -= 3; if (d < 0) idle_check(w, c); } break; }""",
"""    /* saltos condicionales: un caso por condicion (la condicion constante se reduce a leer uno o dos flags) */
#define JCC(N) case 0x70 + (N): { int8_t d = fetch8(w, c); \\
        if (cond(w, c, N)) { c->ip += d; c->cyc -= 3; if (d < 0) idle_check(w, c); } break; }
    JCC(0) JCC(1) JCC(2) JCC(3) JCC(4) JCC(5) JCC(6) JCC(7)
    JCC(8) JCC(9) JCC(10) JCC(11) JCC(12) JCC(13) JCC(14) JCC(15)""")
rep("""        rm_set(w, c, wide, shiftop(w, c, c->reg, v, cnt, wide));
        c->cyc -= cnt & 0x1F; break; }""", """        uint32_t r;
        /* operacion constante en cada rama: el bucle de shiftop pierde su switch interno */
        switch (c->reg) {
        case 0: r = shiftop(w, c, 0, v, cnt, wide); break;
        case 1: r = shiftop(w, c, 1, v, cnt, wide); break;
        case 2: r = shiftop(w, c, 2, v, cnt, wide); break;
        case 3: r = shiftop(w, c, 3, v, cnt, wide); break;
        case 4: r = shiftop(w, c, 4, v, cnt, wide); break;
        case 5: r = shiftop(w, c, 5, v, cnt, wide); break;
        case 6: r = shiftop(w, c, 6, v, cnt, wide); break;
        default: r = shiftop(w, c, 7, v, cnt, wide); break;
        }
        rm_set(w, c, wide, r);
        c->cyc -= cnt & 0x1F; break; }""")

open(p, 'w', encoding='utf-8').write(s)
print("ok")
