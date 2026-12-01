<p align="center"><img src="assets/dreamswan.webp" alt="DreamSwan" width="560"></p>

# DreamSwan — WonderSwan & WonderSwan Color emulator for Sega Dreamcast

**English** · [Español](README.es.md)

> A free, gratis, made-for-fun hobby project. **It is not for sale** — if someone charged you for it, you were cheated.
> It contains **no games**: bring your own legal backups.

**Author:** Alfon "Ryo Suzuki" — [www.segasaturno.com](https://www.segasaturno.com)
**Status:** beta (v0.9). Tested a lot on PC and in Flycast; real Dreamcast hardware testing is just starting.

---

## Why this exists
I only wanted one thing: to play *Makaimura* (the WonderSwan version of Ghosts'n Goblins) on my Dreamcast. There was no
WonderSwan emulator for the console, so I started writing a small one just for that game… and it kept growing until it
became a full WonderSwan / WonderSwan Color emulator that runs almost the whole library. DreamSwan is the result.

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
| Big games | games up to 16 MB are streamed from the disc in 64 KB pieces |
| Windows kit | PowerShell + the `tar.exe` that ships with Windows (to open compressed files) + `img4dc` (to write the CDI) |
| Libraries | KallistiOS, zlib, newlib |

## Features
- WonderSwan (mono) and WonderSwan Color, horizontal and vertical games (rotated automatically).
- Game saves to the VMU (it **asks first**), 3 save states per game, cartridge clock, internal EEPROM with owner profile.
- 240p (320×240) and 480 video, a "TV safe" mode for CRT televisions, English and Spanish interface.
- File browser with long real file names, pause menu (hold START, or L+R+START), credits.

## Make a disc: drag and drop (Windows)
1. Download `DreamSwan-v0.9-kit.zip` from the [Releases](../../releases) page and unzip it.
2. **Drag your games onto `CREAR-DISCO.bat`** — loose `.ws` / `.wsc` files, a folder, or compressed files (`.zip`, `.7z`, `.rar`).
3. Next to what you dragged you get a folder with a **`.cdi`** (burn it to a CD-R) and a **`GDI`** folder (GDEMU, Flycast).

A folder or compressed file keeps one good copy of each game (no bad dumps, hacks or duplicates) plus the best fan
translation of each; `CREAR-DISCO-TODO.bat` keeps everything. If it does not fit one CD-R it makes several discs. The games
keep their real names on the disc. Full instructions, controls and options: [`kit/README-EN.txt`](kit/README-EN.txt).

## Compatibility
**What was tested.** About 210 files: a complete WonderSwan / WonderSwan Color collection (one good copy of each game —
around 200 titles, mono and colour) plus 12 fan translations. Each one was run on PC with scripted input for at least a
minute (translations: six minutes, also pressing every button in turn), checking that it boots, the picture keeps changing,
sound is produced, no unimplemented CPU instruction is hit, and that the Dreamcast renderer matches the software one
(0 pixels of difference). Many were also checked by eye from captured frames. Several were run in Flycast.

**What this does *not* mean.** I did not play every game to the end. "Works" means it starts, shows its menus, runs and
reacts; a bug deep inside a game can still exist. Please report anything you find.

**Known issues and limits**
- **Speed:** the CPU is interpreted. Most games run at full speed in Flycast, but some heavy ones may be tight on a real
  Dreamcast (candidates: Clock Tower, Crazy Climber, Gekitou Crash Gear Turbo, Mingle Magnet, SD Gundam Eiyuuden).
  A recompiler (V30MZ → SH-4) is the planned fix.
- **The biggest game (16 MB, Beat Mania)** is streamed from the disc and runs at about 88–100 % speed in the songs.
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
- **DreamSwan is free (gratis) and not for sale.** It is a hobby project made for fun. You may use, study, modify and share
  it for free; you may **not** sell it or charge for it, bundle it in a paid product, or distribute it with ads. See
  [`LICENSE`](LICENSE) (a plain-language non-commercial licence, with a Spanish summary).
- **No games included, none offered.** DreamSwan contains no game data and this project does not host, link to or distribute
  any. Use only copies you have the right to use — for example, dumps of cartridges you own — and follow the laws of your
  country.
- **No affiliation.** WonderSwan, WonderSwan Color, SwanCrystal, Bandai, Bandai Namco, Sega, Dreamcast and every other name
  are trademarks of their owners and are used only to say what the program works with. This is an independent fan project,
  not endorsed by them.
- **No warranty.** Provided "as is". The author is not responsible for any damage to discs, consoles, memory cards or data.
- **Third-party parts** keep their own licences: KallistiOS, zlib, newlib and `img4dc` (used by the Windows kit) — see
  [`kit/licencias/`](kit/licencias/).
- This text is a plain-language statement, not legal advice.

## Credits and thanks
- **Alfon "Ryo Suzuki"** — idea, design, testing and direction. [www.segasaturno.com](https://www.segasaturno.com)
- Programmed with the help of **Claude** (Anthropic) as an AI programming assistant.
- The **WSdev wiki** community, for documenting the WonderSwan hardware.
- The **KallistiOS** developers and the Dreamcast homebrew scene. **Flycast**, for making testing possible.
- **SiZiOUS / Kazade** for `img4dc`.

## Contributing
Bug reports (with the game name and what happens) are very welcome. Pull requests too, under the same licence.
