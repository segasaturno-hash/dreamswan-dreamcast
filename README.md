# DreamSwan — WonderSwan / WonderSwan Color emulator for Sega Dreamcast

DreamSwan runs WonderSwan and WonderSwan Color games on a Sega Dreamcast (real hardware from a CD-R or a GDEMU, and
emulators such as Flycast). It is written in C on top of [KallistiOS](https://github.com/KallistiOS/KallistiOS).
Graphics are drawn by the PowerVR (PVR) hardware: the core describes each frame as a scene of tile and sprite quads
(4bpp paletted atlas in VRAM), with a software renderer only as a fallback for effects the PVR cannot represent.

**Author:** Alfon "Ryo Suzuki" — [www.segasaturno.com](https://www.segasaturno.com)

**DreamSwan contains no games.** Use only copies you have the right to use, for example dumps of cartridges you own.

## Make a disc (Windows) — drag and drop
Download the kit from the Releases page, unzip it, and **drag your games onto `CREAR-DISCO.bat`**: `.ws` / `.wsc` files,
a folder, or compressed files (`.zip`, `.7z`, `.rar`). You get a `.cdi` (burn it to a CD-R) and a `GDI` folder (GDEMU,
Flycast). A folder or compressed file keeps one good copy of each game (no bad dumps, hacks or duplicates) and the best
fan translation of each; `CREAR-DISCO-TODO.bat` keeps everything. If it does not fit one CD-R it makes several discs.
Game names on the disc are the real file names (long, with spaces, accents and symbols; Rock Ridge).
See `kit/README-EN.txt` (English) and `kit/LEEME.txt` (Spanish) for controls, video modes (240p/480, CRT safe area),
game saves to VMU (asks first), save states, and limitations.

## Features
- PowerVR scene renderer with software fallback; audio on the AICA at 24 kHz with dynamic rate control.
- Mono and colour games, vertical games (rotated automatically), games up to 16 MB (paged from the disc).
- Game saves to the VMU (only if you agree), 3 save states per game, cartridge RTC, owner profile in the internal EEPROM.
- 240p (320x240) and 480 video, "TV safe" mode for CRTs; English and Spanish interface.
- File browser with long names, pause menu (hold START, or L+R+START), credits.

## Origin
The core (`core/ws.c`: NEC V30MZ CPU, memory/bank mapping, IRQs, timers, mono and colour video, 4-channel audio,
EEPROM, DMA, LCD windows) is original code written from scratch for this project from the public WonderSwan hardware
documentation (the WSdev wiki). It is not derived from any existing emulator. The CPU is checked against an independent
reference model written in Python (`tests/gen_vectors.py`, 23,636 test vectors).

## Build
Needs a KallistiOS toolchain (`source ~/dc/kos/environ.sh`).
```
make                                  # wsdc.elf (ROMs are picked in the browser)
make ROMDISK=game.ws                  # .elf with one game embedded (/rd)
./make-disc.sh games_folder out       # GDI image with a folder of .ws/.wsc
bash kit/make-kit.sh                  # the Windows kit: build-kit/wsdc-kit(.zip)
python3 tools/gen-splash.py           # regenerate dc/splash_img.c from assets/dreamswan.webp
```
PC tests (no Dreamcast needed): `make pc-test` (CPU vectors and core tests), `make pc-gpu ROM=game.ws` (PVR output vs.
software renderer, pixel by pixel), `tests/sweep.c` and `tools/sweep.sh` (compatibility sweep with scripted input).
`ESTADO.md` (Spanish) is the development log with measurements and pending work.

## Licence
MIT (see `LICENSE`). Third-party: KallistiOS, zlib and img4dc (used by the Windows kit) keep their own licences, see
`kit/licencias/`. The splash image `assets/dreamswan.webp` is not covered by the MIT licence. WonderSwan, WonderSwan
Color and SwanCrystal are trademarks of their owners; this is an independent fan project.

---

# DreamSwan — emulador de WonderSwan / WonderSwan Color para Sega Dreamcast

DreamSwan ejecuta juegos de WonderSwan y WonderSwan Color en una Sega Dreamcast (consola real desde CD-R o GDEMU, y
emuladores como Flycast). Está escrito en C sobre [KallistiOS](https://github.com/KallistiOS/KallistiOS). Los gráficos
los dibuja la PVR por hardware, con render por software solo de respaldo.

**Autor:** Alfon "Ryo Suzuki" — [www.segasaturno.com](https://www.segasaturno.com)

**DreamSwan no incluye ningún juego.** Usa solo copias que tengas derecho a usar, por ejemplo volcados de tus cartuchos.

## Crear un disco (Windows): arrastrar y listo
Descarga el kit de la página de Releases, descomprímelo y **arrastra tus juegos sobre `CREAR-DISCO.bat`**: ficheros
`.ws` / `.wsc`, una carpeta o comprimidos (`.zip`, `.7z`, `.rar`). Obtienes un `.cdi` (para grabar en un CD-R) y una
carpeta `GDI` (GDEMU, Flycast). Con una carpeta o un comprimido se queda con una buena copia de cada juego y la mejor
traducción de cada uno; `CREAR-DISCO-TODO.bat` se queda con todo. Si no cabe en un CD-R, crea varios discos.
Los juegos llevan su nombre real en el disco (largos, con espacios, acentos y símbolos). Mandos, vídeo, partidas en la
VMU, estados y limitaciones: `kit/LEEME.txt`.

## Compilar
Hace falta una toolchain de KallistiOS. Ver los comandos arriba (`make`, `make-disc.sh`, `kit/make-kit.sh`).

## Licencia
MIT (ver `LICENSE`). KallistiOS, zlib e img4dc (usado por el kit de Windows) conservan sus licencias, ver
`kit/licencias/`. La imagen de arranque `assets/dreamswan.webp` no está cubierta por la licencia MIT.
