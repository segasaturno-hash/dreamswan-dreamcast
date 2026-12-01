DreamSwan - WonderSwan / WonderSwan Color emulator for Sega Dreamcast
=====================================================================
(Spanish: LEEME.txt)

HOW TO USE
  Drag your games onto CREAR-DISCO.bat. You can drag:
    - .ws / .wsc files (one or several),
    - a folder,
    - compressed files (.zip, .7z, .rar ...), as they are.
  When it finishes, next to what you dragged you get the folder "DreamSwan - Dreamcast" (or
  "<name> - Dreamcast" for a single game) with:
    - the .cdi : burn it to a CD-R (ImgBurn, Alcohol 120%, DiscJuggler) and play on a real
                 Dreamcast. It also works in emulators.
    - GDI\     : copy this folder to your GDEMU, or open disc.gdi in Flycast.
  With a single game the disc boots it directly. With several you get a file browser.

  If you drag a folder or a compressed file, one good copy of each game is kept (no bad
  dumps, trainers, hacks or duplicates) plus the best fan translation of each one. To keep
  EVERYTHING as it is, drag onto CREAR-DISCO-TODO.bat instead.
  Too big for a CD-R (about 670 MB)? It makes several discs by itself ("disc 1 of 3"...).
  games.txt in the result folder lists what went in.

  Compressed files are opened with the tar.exe that comes with Windows 10/11 (zip, 7z,
  rar...). If one cannot be opened, extract it to a folder and drag the folder (or install
  7-Zip / WinRAR: if present, they are used as a second option).
  Tip: drag a folder or a compressed file instead of hundreds of loose files (Windows
  limits the length of the command line).

  DreamSwan contains no games. Use only copies you have the right to use, for example
  dumps of cartridges you own.

NAMES
  Games are stored on the disc with their REAL name (Rock Ridge, which the Dreamcast reads):
  long (up to about 180 characters), upper and lower case, spaces, brackets, accents, "&"...
  just as they are on your PC. Characters outside Latin-1 (Japanese, Chinese...) show as "?"
  on screen, but the game still opens. Names longer than 44 characters scroll by themselves
  in the browser.

CONTROLS
  Horizontal games: d-pad = X pad; stick or L+d-pad = Y pad; A or Y = A button;
  B or X = B button; START = START.
  Vertical games: the picture is rotated upright automatically; "Rotation" in the menu
  flips it if needed. D-pad = Y pad; stick and face buttons = X pad; L = B; R = A.
  MENU: hold START for a moment (or L+R+START): save/load state, copy game save to VMU,
  Options, reset, load another game, credits, exit.
  OPTIONS: video mode 240p / 480, screen, FPS counter, swap A/B, rotation, game saves to
  VMU, language, and "Save settings to VMU" (1 block; otherwise options go back to the
  defaults at power off).
  In the browser: A opens, B goes up, left/right change page, Y = credits.

LANGUAGE
  The emulator starts in English. Options > Language > Español, then "Save settings to
  VMU" to remember it.

VIDEO
  Starts in 240p (320x240), ideal for CRT TVs over RGB, component or composite. With a VGA
  cable use the 480 mode from the menu.
  Screen:
    Original x1 / x2   exact pixels (x2 only in 480).
    Fit / Full screen  fills the screen (VGA, flat TVs); Full screen stretches.
    TV safe (CRT)      as big as possible inside the central 90 %: CRT TVs crop the edges
                       (overscan), so nothing is lost. With vertical games in 240p the
                       picture has to shrink a little (224 -> 216 lines); better in 480.

GAME SAVES
  Games that save (cartridge SRAM or EEPROM) can copy it to the first VMU found: one file
  per game ("WS" + code), with icon and name. The first time a game saves, the emulator
  ASKS whether to copy it to the VMU and how many blocks it takes. If you say yes, it is
  copied by itself a few seconds after each save (in the background), and when you open the
  menu, change game or exit. If you say no, it will not ask again until you next start the
  game; the menu has "Copy game save to VMU" for when you want it.
  Options > Game saves to VMU: Ask (default), Always (no questions) or Never (the save is
  lost at power off). If the game already has a save on the VMU, it is loaded at start.
  Tip: after saving inside the game, wait for the "Game save copied to the VMU" message (or
  open the menu) before turning the console off.

SAVE STATES
  In the menu: "Save state" and "Load state". 3 slots per game; pick with left/right and
  press A (an occupied slot asks for A again). The state is kept in memory instantly and
  copied to the VMU in the background (about 2 s). They take about 15 to 35 blocks (a VMU
  has 200). A state from another game or another DreamSwan version is not loaded.
  Note: a state includes the cartridge save; loading an old one also rolls the in-game
  save back.

LIMITATIONS
  Mostly tested on Flycast; on a real console busy scenes may run tighter. Games bigger than
  8 MB (the largest WonderSwan games, 16 MB) do not fit in the Dreamcast's 16 MB of RAM: the
  emulator keeps 7 MB in memory and reads the rest from the disc in parts as the game asks
  for them. They work, but they are demanding and may run a bit slow.

LEGAL NOTICE
  DreamSwan is free, GRATIS and NOT FOR SALE: it is a hobby project made for fun. If anyone
  charged you for it, you were cheated. You may use, modify and share it for free (licence:
  licencias\DreamSwan-LICENSE.txt). It contains and offers no games: use only copies you have
  the right to use. Not affiliated with Bandai, Sega or any other trademark owner. Provided
  "as is", without warranty.

CREDITS AND LICENCES
  DreamSwan: Alfon "Ryo Suzuki" (www.segasaturno.com), with help from Claude as programming
  assistant. Original emulation core written from scratch from the public WSdev
  documentation. Built with KallistiOS. Source code and licence (folder licencias\):
  https://github.com/segasaturno-hash/wonderswan-dreamcast
  herramientas\cdi4dc.exe: img4dc by SiZiOUS / Kazade, GNU GPL v3 licence
  (licencias\img4dc-LICENSE.txt). Source: https://github.com/Kazade/img4dc
  (compiled for Windows without changes except for a realpath() helper, see
  cdi4dc_win_compat.c). More third-party notices: licencias\AVISOS.txt
