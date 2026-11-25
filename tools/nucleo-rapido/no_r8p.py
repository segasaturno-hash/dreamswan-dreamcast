"""Quita r8p (puntero a medio registro) para que el cpu_t local no tenga la direccion tomada."""
import re, sys
p = sys.argv[1]
s = open(p, encoding='utf-8').read()
old = "AI uint8_t *r8p(ws_t *w, cpu_t *c, int n) { return (uint8_t *)&c->r[n & 3] + (n >> 2); }"
assert old in s
s = s.replace(old, """/* Registros de 8 bits: 0..3 = AL CL DL BL (byte bajo), 4..7 = AH CH DH BH (byte alto). Sin punteros: si se tomara la
 * direccion de c->r, el cpu_t local no podria vivir en registros. */
AI uint32_t get8(const cpu_t *c, int n) { uint16_t v = c->r[n & 3]; return (n & 4) ? v >> 8 : v & 0xFF; }
AI void set8(cpu_t *c, int n, uint32_t v) {
    uint16_t *r = &c->r[n & 3];
    *r = (n & 4) ? (uint16_t)((*r & 0x00FF) | ((v & 0xFF) << 8)) : (uint16_t)((*r & 0xFF00) | (v & 0xFF));
}""")
s, n1 = re.subn(r"\*r8p\(w, c, (.+?)\) = (.*?);", r"set8(c, \1, \2);", s)
s, n2 = re.subn(r"\*r8p\(w, c, (c->rm|c->reg)\)", r"get8(c, \1)", s)
assert "r8p" not in s, "quedan usos"
open(p, 'w', encoding='utf-8').write(s)
print("set8", n1, "get8", n2)
