"""Mueve el estado de la CPU de ws_t a un cpu_t que el bucle de ejecucion tiene en una variable local."""
import re, sys
p = sys.argv[1]
s = open(p, encoding='utf-8').read()

old_fields = """    /* CPU */
    uint16_t r[8];
    uint16_t sr[4];
    uint16_t ip;
    uint8_t cf, pf, af, zf, sf, of, df, iff, tf;
    uint8_t halted;
    int cyc;
    int ovr;                      /* segmento forzado por prefijo, -1 = ninguno */
    uint8_t mod, reg, rm;
    uint16_t ea;
    uint8_t easeg;
"""
assert old_fields in s
s = s.replace(old_fields, """    /* CPU: el bucle de ejecucion (run_line) trabaja sobre una copia local y la devuelve al acabar la linea */
    cpu_t c;
    int cyc_debt;                 /* ciclos que la CPU debe por un GDMA lanzado con OUT (se cobran al volver) */
""")
s = s.replace("struct ws {", """/* Estado de la CPU. Vive en una variable local mientras se ejecuta una linea: asi las escrituras a la memoria emulada
 * (punteros a bytes, que segun C pueden apuntar a cualquier cosa) no obligan a gcc a releer registros y flags. */
typedef struct {
    uint16_t r[8];
    uint16_t sr[4];
    uint16_t ip;
    uint8_t cf, pf, af, zf, sf, of, df, iff, tf;
    uint8_t halted;
    int cyc;
    int ovr;                      /* segmento forzado por prefijo, -1 = ninguno */
    uint8_t mod, reg, rm;
    uint16_t ea;
    uint8_t easeg;
} cpu_t;

struct ws {""", 1)

s = s.replace("if (words) w->cyc -= 5 + 2 * words;", "if (words) w->cyc_debt += 5 + 2 * words;")
s = s.replace('w->sr[CS], w->ip);\n#endif\n    w->side++;', 'w->c.sr[CS], w->c.ip);\n#endif\n    w->side++;')

a = s.index("/* ---------------------------------------------------------------- bus */")
b = s.index("/* ---------------------------------------------------------------- video */")
reg = s[a:b]

funcs = ["fetch8", "fetch16", "push", "pop", "modrm", "rm_get", "rm_set", "reg_get", "reg_set", "cond", "alu", "szp",
         "shiftop", "do_mul", "do_div", "do_string", "int_call", "idle_check", "getf", "setf", "r8p", "phys", "rd16s",
         "wr16s", "cpu_step"]
fn = "|".join(funcs)
# definiciones: NAME(ws_t *w  ->  NAME(ws_t *w, cpu_t *c
reg = re.sub(r"\b(%s)\(ws_t \*w\b" % fn, r"\1(ws_t *w, cpu_t *c", reg)
# llamadas: NAME(w  ->  NAME(w, c   (pero no las definiciones ya cambiadas)
reg = re.sub(r"\b(%s)\(w\b(?!, cpu_t)" % fn, r"\1(w, c", reg)
# campos
reg = re.sub(r"w->(r|sr|ip|cyc|cf|pf|af|zf|sf|of|df|iff|tf|halted|ovr|mod|reg|rm|ea|easeg)\b", r"c->\1", reg)
# todo el interprete inlineado: si algo recibe &local sin inlinear, el estado vuelve a vivir en memoria
for name in ["getf", "setf", "idle_check", "int_call", "shiftop", "do_mul", "do_div", "do_string"]:
    reg, n = re.subn(r"static (uint16_t|uint32_t|void) %s\(" % name, r"AI \1 %s(" % name, reg)
    assert n == 1, name
s = s[:a] + reg + s[b:]
open(p, 'w', encoding='utf-8').write(s)
print("ok")
