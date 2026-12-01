#!/bin/bash
# Monta el kit para Windows en build-kit/wsdc-kit (y build-kit/wsdc-kit.zip).
# Necesita: KOS, img4dc en ~/bennudc/dc/img4dc (para cdi4dc.exe), mingw-w64, xorriso, python3.
set -e
source ~/dc/kos/environ.sh
HERE=$(cd "$(dirname "$0")/.." && pwd)
OUT=$HERE/build-kit/wsdc-kit
IMG4DC=${IMG4DC:-$HOME/bennudc/dc/img4dc}

make -C "$HERE" clean > /dev/null
make -C "$HERE" > /dev/null
rm -rf "$OUT"; mkdir -p "$OUT/dreamcast" "$OUT/herramientas"

# emulador: sin codificar para GD-ROM, codificado (scramble) para CD-R
sh-elf-objcopy -R .stack -O binary "$HERE/wsdc.elf" "$OUT/dreamcast/1ST_READ.BIN"
SCR=$KOS_BASE/utils/scramble/scramble
[ -x "$SCR" ] || make -s -C "$KOS_BASE/utils/scramble" > /dev/null
"$SCR" "$OUT/dreamcast/1ST_READ.BIN" "$OUT/dreamcast/1ST_READ_CDI.BIN"
"$KOS_BASE/utils/makeip/makeip" -f -g "DREAMSWAN" -c "DREAMSWAN" -i "GD-ROM1/1" "$OUT/dreamcast/IP_GDI.BIN" > /dev/null
"$KOS_BASE/utils/makeip/makeip" -f -g "DREAMSWAN" -c "DREAMSWAN" -i "CD-ROM1/1" "$OUT/dreamcast/IP_CDI.BIN" > /dev/null

# pistas 1 y 2 del GDI (iguales para cualquier juego)
W=$(mktemp -d); trap "rm -rf $W" EXIT
mkdir -p "$W/t1"; echo "DreamSwan - WonderSwan for Dreamcast" > "$W/t1/README.TXT"
xorriso -as mkisofs -quiet -V DREAMSWAN -o "$W/t1.iso" "$W/t1"
cp "$W/t1.iso" "$OUT/dreamcast/track01.iso"; truncate -s $((300 * 2048)) "$OUT/dreamcast/track01.iso"
dd if=/dev/zero of="$OUT/dreamcast/track02.raw" bs=2352 count=300 status=none

# cdi4dc.exe (img4dc, GPLv3) compilado para Windows
x86_64-w64-mingw32-gcc -std=c99 -O2 -static -w -I"$IMG4DC/cdi4dc/inc" -I"$IMG4DC/edc/inc" -I"$IMG4DC/common/inc" \
  "$IMG4DC"/cdi4dc/src/{cdiaudio,cdidata,common,main,tools}.c "$IMG4DC"/common/src/*.c "$IMG4DC"/edc/src/*.c \
  "$HERE/kit/cdi4dc_win_compat.c" -o "$OUT/herramientas/cdi4dc.exe"
cp "$IMG4DC/license.txt" "$OUT/herramientas/img4dc-LICENSE.txt"
cp "$HERE/kit/cdi4dc_win_compat.c" "$OUT/herramientas/"

cp "$HERE/kit/herramientas/crear-disco.ps1" "$OUT/herramientas/"
cp "$HERE/kit/CREAR-DISCO.bat" "$HERE/kit/CREAR-DISCO-TODO.bat" "$HERE/kit/LEEME.txt" "$HERE/kit/README-EN.txt" "$OUT/"
# licencias de lo que lleva el disco (KallistiOS, zlib) y del programa de imagen incluido
mkdir -p "$OUT/licencias"
cp "$KOS_BASE/doc/license/LICENSE.KOS" "$OUT/licencias/KallistiOS-LICENSE.txt"
cp "$HERE/kit/licencias/zlib-LICENSE.txt" "$HERE/kit/licencias/AVISOS.txt" "$OUT/licencias/"
cp "$IMG4DC/license.txt" "$OUT/licencias/img4dc-LICENSE.txt"
cp "$HERE/LICENSE" "$OUT/licencias/DreamSwan-LICENSE.txt"
# fin de linea de Windows
for f in "$OUT/CREAR-DISCO.bat" "$OUT/CREAR-DISCO-TODO.bat" "$OUT/LEEME.txt" "$OUT/README-EN.txt" "$OUT/herramientas/crear-disco.ps1" \
         "$OUT/herramientas/img4dc-LICENSE.txt" "$OUT"/licencias/*; do
  sed -i 's/\r$//; s/$/\r/' "$f"
done
(cd "$HERE/build-kit" && rm -f wsdc-kit.zip && python3 -I -c "import shutil; shutil.make_archive('wsdc-kit', 'zip', '.', 'wsdc-kit')")
ls -la "$OUT" "$OUT/dreamcast" "$OUT/herramientas"
ls -l "$HERE/build-kit/wsdc-kit.zip"
