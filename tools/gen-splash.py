#!/usr/bin/env python3
"""Convierte assets/dreamswan.webp en dc/splash_img.c: 512x384 RGB565 alineado a 32 bytes (pantalla de arranque).
Uso: python3 tools/gen-splash.py   (desde la raiz del repo; necesita Pillow con soporte webp)"""
import os
from PIL import Image

W, H = 512, 384
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
im = Image.open(os.path.join(root, 'assets', 'dreamswan.webp')).convert('RGB').resize((W, H), Image.LANCZOS)
px = im.load()
vals = []
for y in range(H):
    for x in range(W):
        r, g, b = px[x, y]
        vals.append(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3))
out = os.path.join(root, 'dc', 'splash_img.c')
with open(out, 'w') as f:
    f.write('/* generado por tools/gen-splash.py: assets/dreamswan.webp -> %dx%d RGB565 */\n#include <stdint.h>\n' % (W, H))
    f.write('const uint16_t splash_img[%d] __attribute__((aligned(32))) = {\n' % len(vals))
    for i in range(0, len(vals), 16):
        f.write(','.join('0x%04x' % v for v in vals[i:i + 16]) + ',\n')
    f.write('};\n')
print('escrito', out, len(vals) * 2, 'bytes de imagen')
