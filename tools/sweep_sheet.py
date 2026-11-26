"""Hoja de contactos de tests/sweep.c: 8 capturas 224x144 en 2 filas de 4, con el titulo arriba.
uso: python3 tools/sweep_sheet.py salida.rgb salida.png "titulo" """
import sys
from PIL import Image, ImageDraw
raw = open(sys.argv[1], 'rb').read()
W, H, N = 224, 144, len(raw) // (224 * 144 * 3)
sheet = Image.new('RGB', (4 * (W + 4) + 4, 20 + 2 * (H + 4)), (60, 60, 60))
ImageDraw.Draw(sheet).text((4, 4), sys.argv[3], fill=(255, 255, 0))
for i in range(N):
    im = Image.frombytes('RGB', (W, H), raw[i * W * H * 3:(i + 1) * W * H * 3])
    sheet.paste(im, (4 + (i % 4) * (W + 4), 20 + (i // 4) * (H + 4)))
sheet.save(sys.argv[2])
