#!/bin/bash
# Barrido de compatibilidad en PC. D = carpeta con ROMs de nombre corto y lista.txt ("corto<TAB>nombre real").
# Por ROM: tests/sweep.c (1 min con botones automaticos: cabecera, imagen congelada, sonido, opcodes, 8 capturas)
# y tests/test_gpu.c (dc/gpu.c contra el render por software: lo que se veria en la Dreamcast). Resultado en OUT.
#   D=~/wsdc_roms/sweep OUT=~/wsdc_sweep bash tools/sweep.sh
set -e
cd "$(dirname "$0")/.."
D=${D:?carpeta de ROMs}; OUT=${OUT:?carpeta de salida}; FR=${FR:-3600}
mkdir -p "$OUT"
gcc -O2 -Wall -o "$OUT/sweep" tests/sweep.c core/ws.c
gcc -O2 -Itests/kos_stub -o "$OUT/test_gpu" tests/test_gpu.c tests/kos_stub/kos_stub.c dc/gpu.c core/ws.c -lm 2>/dev/null
while IFS=$'\t' read -r short name; do
  [ -n "$short" ] || continue
  id=${short%.*}
  echo "=== $id  $name"
  timeout 300 "$OUT/sweep" "$D/$short" "$FR" "$OUT/$id.rgb" > "$OUT/$id.txt" 2> "$OUT/$id.err" || echo "  SALIDA $?"
  sed 's/^/  /' "$OUT/$id.txt"
  echo "  PVR: $(timeout 600 "$OUT/test_gpu" "$D/$short" 1800 0 | tail -1)"
  v=$(grep -q 'vertical=1' "$OUT/$id.txt" && echo v || true)
  python3 tools/sweep_sheet.py "$OUT/$id.rgb" "$OUT/$id.png" "$id $name" $v
  if [ -n "$v" ]; then                                  # vertical: otra pasada pulsando cada boton por turno
    SWEEP_ALLKEYS=1 "$OUT/sweep" "$D/$short" "$FR" "$OUT/v$id.rgb" > /dev/null 2>&1 || true
    python3 tools/sweep_sheet.py "$OUT/v$id.rgb" "$OUT/v$id.png" "$id $name (todos los botones)" v
  fi
done < "$D/lista.txt"
