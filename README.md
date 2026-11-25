# wsdc — WonderSwan / WonderSwan Color emulator for Dreamcast

A WonderSwan and WonderSwan Color emulator for the Sega Dreamcast, built with KallistiOS.
Graphics are drawn by the PowerVR (PVR) hardware: the core describes each frame as a scene of tile and sprite quads
(4bpp paletted atlas in VRAM), with a software renderer only as a fallback for effects the PVR cannot represent.

**Status:** tested in Flycast — Makaimura for WonderSwan (mono) and Riviera (color, 8 MB) run at full speed
(75 FPS emulated, ~60 images/s, no audio gaps). Not yet tested on real hardware. No save data to VMU yet.

Features: ROM browser (`/cd`, `/rd`, `/pc`), pause menu (L+R+START): screen size (fit / original x1 / x2 / full),
FPS + CPU overlay, A/B swap, rotation for vertical games, reset, load another ROM. AICA audio at 24 kHz with dynamic
rate control. GD-ROM image builder (`make-disc.sh`).

No ROMs are included. Use your own backups.

## Origin
The core (`core/ws.c`: NEC V30MZ CPU, memory/bank mapping, IRQs, timers, mono and color video, 4-channel audio,
EEPROM, DMA, LCD windows) is original code written from scratch for this project from the public WonderSwan hardware
documentation (the WSdev wiki). It is not derived from any existing PC emulator. The CPU is checked against an
independent reference model written in Python (`tests/gen_vectors.py`, 23,636 test vectors).

## Build
```
source ~/dc/kos/environ.sh
make                                  # wsdc.elf, ROMs are picked in the browser
make ROMDISK=game.ws                  # .elf with one ROM embedded (/rd)
./make-disc.sh roms_folder out_folder # GDI image (GDEMU / Flycast) with a folder of .ws/.wsc
```
PC tests (no Dreamcast needed): `make pc-test` (23,636 CPU vectors and core tests), `make pc-gpu ROM=game.ws`
(PVR output vs software renderer, pixel by pixel), `tests/regress.c` (bit-exact hashes with a real ROM).
See `ESTADO.md` (Spanish) for the detailed development log, measurements and pending work.

Credits: Alfonso "Ryo Suzuki" (SEGASaturno), with help from Claude as programming assistant.

---

# wsdc — emulador de WonderSwan / WonderSwan Color para Dreamcast

Emulador de WonderSwan y WonderSwan Color para Dreamcast hecho con KallistiOS. Los gráficos los dibuja la PVR por
hardware: el núcleo describe cada imagen como una escena de quads de tiles y sprites (atlas paletizado de 4 bits en VRAM)
y el render por software solo se usa de respaldo para efectos que la PVR no puede representar.

**Estado:** probado en Flycast — Makaimura for WonderSwan (mono) y Riviera (color, 8 MB) van a velocidad completa
(75 FPS emulados, ~60 imágenes/s, sin cortes de audio). Sin probar aún en consola real. Todavía no guarda en la VMU.

Explorador de ROMs, menú de pausa (L+R+START), tamaños de pantalla, contador de FPS y CPU, audio AICA a 24 kHz con
control de ritmo, y creación de discos GDI con `make-disc.sh`. No incluye ROMs: usa tus propias copias.

Origen: el núcleo (`core/ws.c`) es código original escrito desde cero para este proyecto a partir de la documentación
pública del hardware de la WonderSwan (la wiki WSdev); no deriva de ningún emulador de PC. La CPU se contrasta con un
modelo de referencia independiente en Python (`tests/gen_vectors.py`, 23.636 vectores).

El diario de desarrollo, las medidas y lo pendiente están en `ESTADO.md`.

Créditos: Alfonso "Ryo Suzuki" (SEGASaturno), con ayuda de Claude como asistente de programación.
