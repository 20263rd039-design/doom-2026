#!/bin/bash
# probar-mapas.sh <carpeta de resultados>: juega solo los 68 mapas buscando errores.
# Antes: make -C src doom-test, y freedoom1.wad y freedoom2.wad en wads/
ROOT=$PWD; OUT=$1; mkdir -p "$OUT"
one() { # wad tag args...
  d="$OUT/$2"; mkdir -p "$d"; cd "$d"
  T_BOT=1 T_FRAMES=1500 T_SHOT=60 T_OUT=shot.ppm UBSAN_OPTIONS=print_stacktrace=1 \
   "$ROOT/src/doom-test" -iwad "$ROOT/wads/$1" -config cfg -res ${RES:-400} -skill 4 -warp ${@:3} >log 2>&1
  grep -q TESTOK log && r=ok || r=FAIL
  grep -q 'runtime error\|AddressSanitizer' log && r="$r+san"
  echo "$2 $r"
}
export -f one; export ROOT OUT
{ for e in 1 2 3 4; do for m in 1 2 3 4 5 6 7 8 9; do echo "freedoom1.wad e${e}m$m $e $m"; done; done
  for m in $(seq 1 32); do echo "freedoom2.wad map$m $m"; done; } | xargs -P6 -L1 bash -c 'one "$@"' _
