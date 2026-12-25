#!/bin/bash
# Lanza DOOM (código original de id Software, portado a macOS).
#
#   ./doom.sh                 Freedoom: Phase 1 (4 episodios)
#   ./doom.sh 2               Freedoom: Phase 2 (32 niveles)
#   ./doom.sh /ruta/doom.wad  Tu propio WAD original
#   ./doom.sh 1 -ventana      En ventana (o Ctrl+Cmd+F en el juego)
#   ./doom.sh 1 -clasico      Gráficos originales en vez de los modernos
#   ./doom.sh 1 -clasico -res 800   Clásico con menos resolución: gasta menos batería
#
#   ./doom.sh 1 -solo         Sin Vega, tu compañera
#   ./doom.sh 1 -sinmicro     Con Vega, pero sin usar el micrófono
#
# En el juego: V apaga o enciende el micrófono, X le pide a Vega esperar o venir.
# Arranca a pantalla completa con los gráficos modernos, que ajustan solos su
# resolución para mantener 60 fps. Las opciones extra se pasan al juego.

DOOM="${DOOM_HOME:-$HOME/Games/DOOM}"

case "${1:-1}" in
  1)     wad="$DOOM/wads/freedoom1.wad"; shift ;;
  2)     wad="$DOOM/wads/freedoom2.wad"; shift ;;
  -*)    wad="$DOOM/wads/freedoom1.wad" ;;
  *)     wad="$(cd "$(dirname "$1")" 2>/dev/null && pwd)/$(basename "$1")"; shift ;;
esac

if [ ! -x "$DOOM/DOOM.app/Contents/MacOS/doom" ]; then echo "No encuentro el juego en $DOOM" >&2; exit 1; fi
if [ ! -f "$wad" ]; then echo "No encuentro el archivo de datos: $wad" >&2; exit 1; fi

# Cada juego guarda sus partidas y ajustes por separado.
saves="$DOOM/partidas/$(basename "$wad" | sed 's/\.[^.]*$//')"
mkdir -p "$saves" && cd "$saves" || exit 1

# Pantalla completa, salvo que se pida -ventana.
full=-fullscreen
args=()
for a in "$@"; do
  if [ "$a" = "-ventana" ]; then full=; else args+=("$a"); fi
done

# Como app, para que macOS le dé el micrófono al juego y no a la terminal.
exec open -n -W --stdout "$saves/doom.log" --stderr "$saves/doom.log" "$DOOM/DOOM.app" --args \
  -dir "$saves" -iwad "$wad" $full ${args[@]+"${args[@]}"}
