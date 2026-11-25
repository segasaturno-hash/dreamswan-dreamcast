#!/bin/bash
# Imagen GDI arrancable (GDEMU, Flycast) con wsdc y una carpeta de ROMs.
# Uso: ./make-disc.sh <carpeta con .ws/.wsc (puede tener subcarpetas)> <carpeta de salida> [TITULO]
# El explorador del emulador empieza en /cd: la carpeta de ROMs va tal cual en la raiz del disco.
#
# Pistas (formato GD-ROM, igual que el port de BennuGD2):
#   1: datos, baja densidad (relleno, 300 sectores)
#   2: audio en silencio (lo exige el formato)
#   3: datos, alta densidad desde el sector 45000: IP.BIN en el area de sistema, 1ST_READ.BIN (sin cifrar:
#      el GD-ROM no lo necesita) y las ROMs. (Para CD-R haria falta un CDI con el binario cifrado: no incluido.)
set -e
source ~/dc/kos/environ.sh
HERE=$(cd "$(dirname "$0")" && pwd)
ROMS=$1; OUT=$2; TITLE=${3:-WSDC}
[ -d "$ROMS" ] && [ -n "$OUT" ] || { echo "uso: make-disc.sh <carpeta_roms> <salida> [TITULO]"; exit 1; }

make -C "$HERE" clean > /dev/null
make -C "$HERE" EXTRA="$EXTRA" > /dev/null

W=$(mktemp -d)
trap "rm -rf $W" EXIT
mkdir -p $W/cd $W/t1 "$OUT"
rm -f "$OUT"/track*.iso "$OUT"/track*.raw "$OUT"/disc.gdi

sh-elf-objcopy -R .stack -O binary "$HERE/wsdc.elf" $W/cd/1ST_READ.BIN
cp -r "$ROMS"/. $W/cd/
~/dc/kos/utils/makeip/makeip -f -g "$TITLE" -c "WSDC" -i "GD-ROM1/1" $W/IP.BIN > /dev/null

# pista 3: ISO desde el sector 45000 con IP.BIN; Rock Ridge + Joliet para nombres largos
xorriso -as mkisofs -quiet -C 0,45000 -V "$TITLE" -G $W/IP.BIN -r -J -l -o "$OUT/track03.iso" $W/cd

echo "wsdc - WonderSwan para Dreamcast" > $W/t1/LEEME.TXT
xorriso -as mkisofs -quiet -V "$TITLE" -o $W/t1.iso $W/t1
cp $W/t1.iso "$OUT/track01.iso"
truncate -s $(( 300 * 2048 )) "$OUT/track01.iso"
dd if=/dev/zero of="$OUT/track02.raw" bs=2352 count=300 status=none

cat > "$OUT/disc.gdi" <<EOF
3
1 0 4 2048 track01.iso 0
2 450 0 2352 track02.raw 0
3 45000 4 2048 track03.iso 0
EOF
ls -la "$OUT"
