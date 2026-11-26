"""Hoja de contactos de tests/sweep.c: 8 capturas 224x144 en 2 filas de 4, con el titulo arriba.
Con "v" como cuarto argumento (juego vertical) las capturas se giran en sentido antihorario, como en la Dreamcast.
uso: python3 tools/sweep_sheet.py salida.rgb salida.png "titulo" [v] """
import sys
from PIL import Image, ImageDraw
raw = open(sys.argv[1], 'rb').read()
W, H = 224, 144
N = len(raw) // (W * H * 3)
vert = len(sys.argv) > 4 and sys.argv[4] == 'v'
tw, th = (H, W) if vert else (W, H)
sheet = Image.new('RGB', (4 * (tw + 4) + 4, 20 + 2 * (th + 4)), (60, 60, 60))
ImageDraw.Draw(sheet).text((4, 4), sys.argv[3], fill=(255, 255, 0))
for i in range(N):
    im = Image.frombytes('RGB', (W, H), raw[i * W * H * 3:(i + 1) * W * H * 3])
    if vert:
        im = im.rotate(90, expand=True)      # PIL: 90 = antihorario
    sheet.paste(im, (4 + (i % 4) * (tw + 4), 20 + (i // 4) * (th + 4)))
sheet.save(sys.argv[2])
