#!/usr/bin/env python3
"""Genera vectores de prueba de CPU con un modelo de referencia independiente (enteros de Python).
Formato por linea: nombre codehex ax bx cx dx flags_in | ax bx cx dx flags_exp mask
Los flags no definidos por la instruccion se excluyen con la mascara."""
import random, sys

CF, PF, AF, ZF, SF, OF = 1, 1 << 2, 1 << 4, 1 << 6, 1 << 7, 1 << 11
ALL = CF | PF | AF | ZF | SF | OF
random.seed(1234)

def sgn(v, bits): return v - (1 << bits) if v & (1 << (bits - 1)) else v
def parity(v): return 0 if bin(v & 0xFF).count("1") & 1 else PF
def szp(r, bits):
    return (ZF if r == 0 else 0) | (SF if r >> (bits - 1) & 1 else 0) | parity(r)

EDGE16 = [0, 1, 2, 3, 0x0F, 0x10, 0x7F, 0x80, 0x81, 0xFF, 0x100, 0x7FFF, 0x8000, 0x8001, 0xFFFE, 0xFFFF, 0x1234, 0xABCD]
EDGE8 = [0, 1, 2, 0x0F, 0x10, 0x7F, 0x80, 0x81, 0xFE, 0xFF, 0x55, 0xAA]

def vals(bits, n=40):
    e = EDGE16 if bits == 16 else EDGE8
    m = (1 << bits) - 1
    return e + [random.getrandbits(bits) & m for _ in range(n)]

def rflags():
    f = 0
    for b in (CF, PF, AF, ZF, SF, OF):
        if random.getrandbits(1): f |= b
    return f

out = []
def emit(name, code, regs, fin, exp_regs, fexp, mask):
    out.append("%s %s %04x %04x %04x %04x %04x | %04x %04x %04x %04x %04x %04x" %
               (name, code.hex(), *regs, fin, *exp_regs, fexp, mask))

# ---- ALU (ADD OR ADC SBB AND SUB XOR CMP): op r,r  (ax,bx) 16 y (al,bl) 8
names = ["add", "or", "adc", "sbb", "and", "sub", "xor", "cmp"]
def alu_ref(op, a, b, cin, bits):
    m = (1 << bits) - 1
    if op in (0, 2):
        c = cin if op == 2 else 0
        r = a + b + c
        cf = CF if r > m else 0
        af = AF if ((a & 15) + (b & 15) + c) > 15 else 0
        s = sgn(a, bits) + sgn(b, bits) + c
        of = OF if not (-(1 << (bits - 1)) <= s < (1 << (bits - 1))) else 0
        r &= m
        return r, cf | af | of | szp(r, bits), ALL
    if op in (3, 5, 7):
        c = cin if op == 3 else 0
        r = a - b - c
        cf = CF if a < b + c else 0
        af = AF if (a & 15) < (b & 15) + c else 0
        s = sgn(a, bits) - sgn(b, bits) - c
        of = OF if not (-(1 << (bits - 1)) <= s < (1 << (bits - 1))) else 0
        r &= m
        return r, cf | af | of | szp(r, bits), ALL
    r = (a | b) if op == 1 else (a & b) if op == 4 else (a ^ b)
    return r, szp(r, bits), ALL & ~AF          # CF=OF=0, AF indefinido

for op in range(8):
    for bits in (16, 8):
        for _ in range(300):
            a, b = random.choice(vals(bits, 8)), random.choice(vals(bits, 8))
            ax = random.getrandbits(16) if bits == 8 else a
            bx = random.getrandbits(16) if bits == 8 else b
            if bits == 8: ax = (ax & 0xFF00) | a; bx = (bx & 0xFF00) | b
            fin = rflags()
            r, f, mask = alu_ref(op, a, b, 1 if fin & CF else 0, bits)
            if op == 7: res_ax = ax
            elif bits == 16: res_ax = r
            else: res_ax = (ax & 0xFF00) | r
            code = bytes([(op << 3) | (3 if bits == 16 else 2), 0xC3])   # op ax,bx / op al,bl
            fe = (f & mask) | (fin & ~mask & 0xFFFF)
            emit("%s%d" % (names[op], bits), code, (ax, bx, 0, 0), fin, (res_ax, bx, 0, 0), fe, mask)

# ---- INC / DEC / NEG / NOT
for bits in (16, 8):
    m = (1 << bits) - 1
    for a in vals(bits, 30):
        fin = rflags()
        ax = a if bits == 16 else (random.getrandbits(8) << 8) | a
        def keep(r): return (ax & ~m & 0xFFFF) | r
        # inc
        r = (a + 1) & m
        f = (fin & CF) | szp(r, bits) | (AF if (a & 15) == 15 else 0) | (OF if a == (m >> 1) else 0)
        code = bytes([0x40]) if bits == 16 else bytes([0xFE, 0xC0])
        emit("inc%d" % bits, code, (ax, 0, 0, 0), fin, (keep(r), 0, 0, 0), f, ALL)
        # dec
        r = (a - 1) & m
        f = (fin & CF) | szp(r, bits) | (AF if (a & 15) == 0 else 0) | (OF if a == (m >> 1) + 1 else 0)
        code = bytes([0x48]) if bits == 16 else bytes([0xFE, 0xC8])
        emit("dec%d" % bits, code, (ax, 0, 0, 0), fin, (keep(r), 0, 0, 0), f, ALL)
        # neg
        r = (-a) & m
        f = (CF if a else 0) | (AF if a & 15 else 0) | (OF if a == (m >> 1) + 1 else 0) | szp(r, bits)
        code = bytes([0xF7 if bits == 16 else 0xF6, 0xD8])
        emit("neg%d" % bits, code, (ax, 0, 0, 0), fin, (keep(r), 0, 0, 0), f, ALL)
        # not (no toca flags)
        r = (~a) & m
        code = bytes([0xF7 if bits == 16 else 0xF6, 0xD0])
        emit("not%d" % bits, code, (ax, 0, 0, 0), fin, (keep(r), 0, 0, 0), fin & ALL, ALL)

# ---- Desplazamientos y rotaciones por CL (0..20) y por 1
def shift_ref(kind, a, c, cin, bits):
    m = (1 << bits) - 1
    msb = lambda v: (v >> (bits - 1)) & 1
    if kind == 0:   # ROL
        k = c % bits; r = ((a << k) | (a >> (bits - k))) & m if k else a
        cf = r & 1
    elif kind == 1: # ROR
        k = c % bits; r = ((a >> k) | (a << (bits - k))) & m if k else a
        cf = msb(r)
    elif kind == 2: # RCL (bits+1)
        n = bits + 1; v = (cin << bits) | a; k = c % n
        v = ((v << k) | (v >> (n - k))) & ((1 << n) - 1) if k else v
        r, cf = v & m, (v >> bits) & 1
    elif kind == 3: # RCR
        n = bits + 1; v = (cin << bits) | a; k = c % n
        v = ((v >> k) | (v << (n - k))) & ((1 << n) - 1) if k else v
        r, cf = v & m, (v >> bits) & 1
    elif kind in (4, 6):  # SHL
        r = (a << c) & m; cf = (a >> (bits - c)) & 1 if c <= bits else 0
    elif kind == 5:  # SHR
        r = a >> c if c < bits else 0; cf = (a >> (c - 1)) & 1 if c <= bits else 0
    else:            # SAR
        s = sgn(a, bits); k = min(c, bits)
        r = (s >> k) & m; cf = (s >> (k - 1)) & 1
    return r, cf

for kind in range(8):
    if kind == 6: continue
    for bits in (16, 8):
        m = (1 << bits) - 1
        for _ in range(250):
            a = random.choice(vals(bits, 10))
            c = random.choice([0, 1, 1, 1, 2, 3, 7, 8, 9, 15, 16, 17, 20, random.randrange(21)])
            fin = rflags()
            ax = a if bits == 16 else (random.getrandbits(8) << 8) | a
            keep = lambda r: (ax & ~m & 0xFFFF) | r
            by_cl = c != 1
            if by_cl:
                code = bytes([0xD3 if bits == 16 else 0xD2, 0xC0 | (kind << 3)])
            else:
                code = bytes([0xD1 if bits == 16 else 0xD0, 0xC0 | (kind << 3)])
            cnt = c
            if cnt == 0:
                emit("sh%d_%d" % (kind, bits), code, (ax, 0, 0 | cnt, 0), fin, (ax, 0, cnt, 0), fin & ALL, ALL)
                continue
            r, cf = shift_ref(kind, a, cnt, 1 if fin & CF else 0, bits)
            f = fin & ALL
            f = (f & ~CF) | (CF if cf else 0)
            mask = ALL
            if kind >= 4:  # SZP definidos; AF indefinido
                f = (f & ~(SF | ZF | PF)) | szp(r, bits); mask &= ~AF
            if cnt == 1:
                if kind in (0, 2, 4): f = (f & ~OF) | (OF if ((r >> (bits - 1)) & 1) ^ cf else 0)
                elif kind in (1, 3): f = (f & ~OF) | (OF if ((r >> (bits - 1)) ^ (r >> (bits - 2))) & 1 else 0)
                elif kind == 5: f = (f & ~OF) | (OF if (a >> (bits - 1)) & 1 else 0)
                else: f &= ~OF
            else:
                mask &= ~OF  # OF indefinido con cuenta > 1
            emit("sh%d_%d" % (kind, bits), code, (ax, 0, cnt, 0), fin, (keep(r), 0, cnt, 0), (f & mask) | (fin & ~mask & 0xFFFF), mask)

# ---- MUL / IMUL / DIV / IDIV (operando BX / BL)
for bits in (16, 8):
    m = (1 << bits) - 1
    for _ in range(400):
        a, b = random.choice(vals(bits, 6)), random.choice(vals(bits, 6))
        fin = rflags()
        dx = random.getrandbits(16)
        ax = (random.getrandbits(16) if bits == 8 else a)
        if bits == 8: ax = (ax & 0xFF00) | a
        bx = (random.getrandbits(16) & ~m & 0xFFFF) | b
        # MUL
        p = (ax & m) * b
        if bits == 16: rax, rdx = p & 0xFFFF, p >> 16
        else: rax, rdx = p & 0xFFFF, dx
        f = (CF | OF) if (p >> bits) else 0
        mask = CF | OF
        code = bytes([0xF7 if bits == 16 else 0xF6, 0xE3])
        emit("mul%d" % bits, code, (ax, bx, 0, dx), fin, (rax, bx, 0, rdx), (f & mask) | (fin & ~mask & 0xFFFF), mask)
        # IMUL
        p = sgn(ax & m, bits) * sgn(b, bits)
        pm = p & ((1 << (2 * bits)) - 1)
        if bits == 16: rax, rdx = pm & 0xFFFF, pm >> 16
        else: rax, rdx = pm & 0xFFFF, dx
        f = (CF | OF) if p != sgn(pm & m, bits) else 0
        code = bytes([0xF7 if bits == 16 else 0xF6, 0xEB])
        emit("imul%d" % bits, code, (ax, bx, 0, dx), fin, (rax, bx, 0, rdx), (f & mask) | (fin & ~mask & 0xFFFF), mask)
        # DIV (solo sin excepcion)
        if bits == 16:
            n = (dx << 16) | ax
            if b != 0 and n // b <= 0xFFFF:
                emit("div16", bytes([0xF7, 0xF3]), (ax, bx, 0, dx), fin, (n // b, bx, 0, n % b), fin & ALL, 0)
            n = sgn((dx << 16) | ax, 32)
            if b != 0:
                d = sgn(b, 16); q = int(n / d) if abs(n) < 2**52 else 0
                q = abs(n) // abs(d) * (1 if (n < 0) == (d < 0) else -1); r = n - q * d
                if -32767 <= q <= 32767:
                    emit("idiv16", bytes([0xF7, 0xFB]), (ax, bx, 0, dx), fin, (q & 0xFFFF, bx, 0, r & 0xFFFF), fin & ALL, 0)
        else:
            n = ax
            if b != 0 and n // b <= 0xFF:
                emit("div8", bytes([0xF6, 0xF3]), (ax, bx, 0, dx), fin, (((n % b) << 8) | (n // b), bx, 0, dx), fin & ALL, 0)
            n = sgn(ax, 16)
            if b != 0:
                d = sgn(b, 8); q = abs(n) // abs(d) * (1 if (n < 0) == (d < 0) else -1); r = n - q * d
                if -127 <= q <= 127:
                    emit("idiv8", bytes([0xF6, 0xFB]), (ax, bx, 0, dx), fin, ((((r & 0xFF) << 8) | (q & 0xFF)), bx, 0, dx), fin & ALL, 0)

# ---- BCD / conversiones
for al in range(256):
    for ah in (0, 0x12, 0xFF):
        for fin in (0, CF, AF, CF | AF):
            ax = (ah << 8) | al
            # DAA
            a, cf0 = al, 1 if fin & CF else 0; cf = 0; af = 0
            if (a & 15) > 9 or fin & AF: a += 6; cf = cf0 or a > 0xFF; a &= 0xFF; af = 1
            if al > 0x99 or cf0: a = (a + 0x60) & 0xFF; cf = 1
            else: cf = 0
            f = (CF if cf else 0) | (AF if af else 0) | szp(a, 8); mask = CF | AF | SF | ZF | PF
            emit("daa", bytes([0x27]), (ax, 0, 0, 0), fin, ((ah << 8) | a, 0, 0, 0), (f & mask) | (fin & ~mask & 0xFFFF), mask)
            # DAS
            a, cf = al, 0; af = 0
            if (a & 15) > 9 or fin & AF: cf = cf0 or al < 6; a = (a - 6) & 0xFF; af = 1
            if al > 0x99 or cf0: a = (a - 0x60) & 0xFF; cf = 1
            f = (CF if cf else 0) | (AF if af else 0) | szp(a, 8)
            emit("das", bytes([0x2F]), (ax, 0, 0, 0), fin, ((ah << 8) | a, 0, 0, 0), (f & mask) | (fin & ~mask & 0xFFFF), mask)
            # AAA
            m2 = CF | AF
            if (al & 15) > 9 or fin & AF: nax = ((ax + 0x106) & 0xFFFF) & 0xFF0F; f = CF | AF
            else: nax = ax & 0xFF0F; f = 0
            emit("aaa", bytes([0x37]), (ax, 0, 0, 0), fin, (nax, 0, 0, 0), (f & m2) | (fin & ~m2 & 0xFFFF), m2)
            # AAS
            if (al & 15) > 9 or fin & AF: nax = ((ax - 6) & 0xFFFF); nax = (nax & 0xFF) | ((((nax >> 8) - 1) & 0xFF) << 8); nax &= 0xFF0F; f = CF | AF
            else: nax = ax & 0xFF0F; f = 0
            emit("aas", bytes([0x3F]), (ax, 0, 0, 0), fin, (nax, 0, 0, 0), (f & m2) | (fin & ~m2 & 0xFFFF), m2)
    # AAM / AAD
    ax = (random.getrandbits(8) << 8) | al
    fin = rflags()
    nax = (((al // 10) << 8) | (al % 10)); f = szp(nax & 0xFF, 8); mk = SF | ZF | PF
    emit("aam", bytes([0xD4, 0x0A]), (ax, 0, 0, 0), fin, (nax, 0, 0, 0), (f & mk) | (fin & ~mk & 0xFFFF), mk)
    r = ((ax & 0xFF) + (ax >> 8) * 10) & 0xFF
    emit("aad", bytes([0xD5, 0x0A]), (ax, 0, 0, 0), fin, (r, 0, 0, 0), (szp(r, 8) & mk) | (fin & ~mk & 0xFFFF), mk)
for v in vals(16, 40):
    fin = rflags()
    emit("cbw", bytes([0x98]), (v, 0, 0, 0), fin, (((v & 0xFF) | (0xFF00 if v & 0x80 else 0)), 0, 0, 0), fin & ALL, 0)
    emit("cwd", bytes([0x99]), (v, 0, 0, 0), fin, (v, 0, 0, 0xFFFF if v & 0x8000 else 0), fin & ALL, 0)

open(sys.argv[1] if len(sys.argv) > 1 else "tests/vectors.txt", "w").write("\n".join(out) + "\n")
print(len(out), "vectores")
