<p align="center"><img src="assets/dreamswan.webp" alt="DreamSwan" width="560"></p>

# DreamSwan — WonderSwan & WonderSwan Color emulator for Sega Dreamcast

**English** · [Español](README.es.md)

> A free, gratis, made-for-fun hobby project. **It is not for sale** — if someone charged you for it, you were cheated.
> It contains **no games**: bring your own legal backups if you want to play.
>
> **Español:** proyecto gratuito, hecho por diversión y que **no se puede vender**. No incluye ningún juego: aporta tus propios
> backups legales. Emulador de WonderSwan / WonderSwan Color para Dreamcast. Texto completo en español: [README.es.md](README.es.md).

**Author:** Alfonso M. González "Ryo Suzuki" — [SEGASaturno](https://www.segasaturno.com), developed with the help of
Claude (Anthropic's AI) as a programming assistant.
**Status:** beta (v0.9). Tested a lot on PC and in Flycast; real Dreamcast hardware testing is just starting.

---

## Why this exists
I only wanted one thing: to play *Makaimura* (the WonderSwan version of Ghosts'n Goblins) on my Dreamcast. WonderSwan
emulation on the console had not got very far, so I started writing a small emulator just for that game… and it kept
growing until it became a full WonderSwan / WonderSwan Color emulator that runs the whole library. DreamSwan is the result.

## What it is (and what it is not)
- **An original emulator.** The core (`core/ws.c`) was written from scratch for this project, using the public WonderSwan
  hardware documentation (mainly the [WSdev wiki](https://ws.nesdev.org/)). It is **not** a port of, and does not contain
  code from, any other emulator (not Mednafen, not ares, not anything else).
- For a handful of *undocumented* details (for example the default contents of the console's owner profile or what the serial
  port reports with no cable) I made DreamSwan behave like other well-known emulators are known to behave, because games
  depend on it. That is matching behaviour, not copying code.
- Written in C for the Dreamcast's SH-4 CPU with [KallistiOS](https://github.com/KallistiOS/KallistiOS).

## What it uses
| Part | How |
|---|---|
| CPU | own interpreter of the NEC V30MZ (the WonderSwan CPU), checked against an independent Python reference model with 23,636 test vectors |
| Graphics | the Dreamcast's **PowerVR** draws every frame as tile/sprite quads from a paletted atlas in video memory; a software renderer is only a fallback for effects the PVR cannot express (a test compares both, pixel by pixel) |
| Sound | the **AICA** sound chip at 24 kHz with dynamic rate control |
| Controllers / saves | Maple bus: controller, **VMU** (game saves and save states, only if you agree) |
| Big games | **paged ROM**: games up to 16 MB are read from the disc in parts (64 KB blocks) |
| Windows kit | PowerShell + the `tar.exe` that ships with Windows (to open compressed files) + `img4dc` (to write the CDI) |
| Libraries | KallistiOS, zlib, newlib |

## Features
- WonderSwan (mono) and WonderSwan Color, horizontal and vertical games (rotated automatically).
- Game saves to the VMU (it **asks first**), 3 save states per game, cartridge clock, internal EEPROM with owner profile.
- 240p (320×240) and 480 video, a "TV safe" mode for CRT televisions, English and Spanish interface.
- File browser with long real file names, pause menu (hold START, or L+R+START), credits.

## Screenshots
<p align="center">
<img src="docs/screenshots/splash.png" alt="DreamSwan start-up screen" width="31%">
<img src="docs/screenshots/makaimura-gameplay.png" alt="Makaimura running on DreamSwan" width="31%">
<img src="docs/screenshots/pause-menu.png" alt="Pause menu" width="31%">
</p>
<p align="center"><em>Start-up screen · Makaimura running (captured in Flycast) · pause menu</em></p>

## Make a disc: drag and drop (Windows)
1. Download `DreamSwan-v0.9-kit.zip` from the [Releases](../../releases) page and unzip it.
2. **Drag your games onto `CREAR-DISCO.bat`** — `.ws` / `.wsc` files, a folder, or a compressed file (`.zip`, `.7z`, `.rar`).
3. Next to what you dragged you get a folder with a **`.cdi`** (burn it to a CD-R) and a **`GDI`** folder (GDEMU, Flycast).

Everything you drag goes on the disc, as it is, with its real file name. If it does not fit one CD-R it makes several
discs by itself. Full instructions, controls and options: [`kit/README-EN.txt`](kit/README-EN.txt).

## Compatibility
Around 200 games have been tested, which is the whole WonderSwan / WonderSwan Color catalogue (mono and colour), plus fan
translations. Each one was run on PC with scripted input for at least a minute, checking that it boots, the picture keeps
changing, sound is produced, no unimplemented CPU instruction is hit, and that the Dreamcast renderer matches the software
one (0 pixels of difference). Many were also checked by eye from captured frames, and several were run in Flycast.

**Note:** I did not play every game to the end. "Works" means it starts, shows its menus, runs and
reacts; a bug deep inside a game can still exist. Please report anything you find.

**Known issues and limits**
- **Speed:** the CPU is interpreted. Most games run at full speed in Flycast, but some heavy ones may be tight on a real
  Dreamcast (candidates: Clock Tower, Crazy Climber, Gekitou Crash Gear Turbo, Mingle Magnet, SD Gundam Eiyuuden).
  A recompiler (V30MZ → SH-4) is the planned fix.
- **The biggest game (16 MB, Beat Mania)** is a paged ROM: it is read from the disc in parts, and runs at about 88–100 % speed in the songs.
- **Not emulated:** Hyper Voice (an extra sound mode of the Color model), the DMA "hold" mode, writing the cartridge clock,
  link cable and modem (the serial port behaves as "nothing connected": no multi-console play, no Mobile Wonder Gate).
- **Real hardware:** not yet verified; timing and the CD-R read speed may differ from Flycast.
- Characters outside Latin-1 (Japanese, Chinese…) in file names show as `?` on screen; the game still opens.

## Build from source
You need a KallistiOS toolchain (`source ~/dc/kos/environ.sh`).
```
make                                  # wsdc.elf (games are picked in the browser)
make ROMDISK=game.ws                  # .elf with one game embedded (/rd)
./make-disc.sh games_folder out       # GDI image with a folder of .ws/.wsc
bash kit/make-kit.sh                  # the Windows kit: build-kit/wsdc-kit(.zip)
python3 tools/gen-splash.py           # regenerate dc/splash_img.c from assets/dreamswan.webp
```
PC tests (no Dreamcast needed): `make pc-test` (CPU vectors and core tests), `make pc-gpu ROM=game.ws` (PVR output vs.
software renderer), `tests/sweep.c` + `tools/sweep.sh` (compatibility sweep with scripted input).
`ESTADO.md` (Spanish) is the development log with measurements and pending work.

## Roadmap / to do
- Test on real hardware (CD-R and GDEMU) and fix what shows up.
- Faster CPU (cached decoding or a V30MZ → SH-4 recompiler).
- Hyper Voice, DMA hold, link cable between two Dreamcasts (maybe).
- More testing of the less common games and of the fan translations.

## Legal — please read
A non-commercial fan project, made as a hobby for fun, with no connection to Bandai, Bandai Namco or SEGA. It is free and
must not be sold.
- **DreamSwan is free (gratis) and not for sale.** You may use, study, modify and share it for free; you may **not** sell it
  or charge for it, bundle it in a paid product, or distribute it with ads. See [`LICENSE`](LICENSE) (a plain-language
  non-commercial licence, with a Spanish summary).
- **No games included, none offered.** DreamSwan contains no game data and this project does not host, link to or distribute
  any. Bring your own legal backups if you want to play, and follow the laws of your country.
- **No affiliation.** WonderSwan, WonderSwan Color, SwanCrystal, Bandai, Sega, Dreamcast and every other name are trademarks
  of their owners and are used only to say what the program works with.
- **No warranty.** Provided "as is". The author is not responsible for any damage to discs, consoles, memory cards or data.
- **Third-party parts** keep their own licences: KallistiOS, zlib, newlib and `img4dc` (used by the Windows kit) — see
  [`kit/licencias/`](kit/licencias/).
- This text is a plain-language statement, not legal advice.

## Credits and thanks
- **Alfonso M. González "Ryo Suzuki"** ([SEGASaturno](https://www.segasaturno.com)) — idea, design, testing and direction.
- Programmed with the help of **Claude** (Anthropic's AI) as a programming assistant.
- The **WSdev wiki** community, for documenting the WonderSwan hardware.
- The **KallistiOS** developers and the Dreamcast homebrew scene. **Flycast**, for making testing possible.
- **SiZiOUS / Kazade** for `img4dc`.

## Contributing
Bug reports (with the game name and what happens) are very welcome. Pull requests too, under the same licence.
