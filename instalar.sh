#!/bin/bash
# Compila el juego e instala todo en ~/Games/DOOM (o en $DOOM_HOME).
#   ./instalar.sh           instala el juego
#   ./instalar.sh -vega     además descarga el modelo de lenguaje de Vega (4 GB)
set -euo pipefail
cd "$(dirname "$0")"
D="${DOOM_HOME:-$HOME/Games/DOOM}"
WAD_URL="https://github.com/freedoom/freedoom/releases/download/v0.13.0/freedoom-0.13.0.zip"
WAD_SHA="3f9b264f3e3ce503b4fb7f6bdcb1f419d93c7b546f4df3e874dd878db9688f59"
MODELO="qwen3.5:4b"
di() { printf '\n\033[1m%s\033[0m\n' "$*"; }

[ "$(uname)" = Darwin ] || { echo "Este juego es solo para macOS."; exit 1; }
[ "$(sw_vers -productVersion | cut -d. -f1)" -ge 14 ] || { echo "Hace falta macOS 14 o posterior."; exit 1; }
xcode-select -p >/dev/null 2>&1 || { echo "Faltan las herramientas de Apple. Instálalas con: xcode-select --install"; exit 1; }
pgrep -x doom >/dev/null && { echo "Cierra el juego antes de instalar."; exit 1; }
S=/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk; [ -d "$S" ] && export SDKROOT="$S"

di "1/4  Compilando"
make -C src -j"$(sysctl -n hw.ncpu)" doom

di "2/4  Preparando las texturas para la gráfica"
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
clang -fobjc-arc -O2 herramientas/comprimir.m -o "$tmp/comprimir" -framework Foundation -framework ImageIO -framework CoreGraphics
"$tmp/comprimir" src/modelos

di "3/4  Datos del juego (Freedoom 0.13.0, libre)"
mkdir -p "$D/wads" "$D/partidas"
if [ ! -f "$D/wads/freedoom1.wad" ] || [ ! -f "$D/wads/freedoom2.wad" ]; then
  curl -fL --progress-bar "$WAD_URL" -o "$tmp/freedoom.zip"
  echo "$WAD_SHA  $tmp/freedoom.zip" | shasum -a 256 -c - >/dev/null || { echo "La descarga no coincide con la original; no la uso."; exit 1; }
  unzip -qj "$tmp/freedoom.zip" '*/freedoom1.wad' '*/freedoom2.wad' '*/COPYING.txt' '*/CREDITS.txt' -d "$D/wads"
fi

di "4/4  Instalando en $D"
rsync -a src/modelos "$D/"
bash herramientas/app.sh src/doom "$D"
cp doom.sh "$D/doom.sh"; chmod +x "$D/doom.sh"

if [ "${1:-}" = "-vega" ]; then
  command -v ollama >/dev/null || { echo "Para que Vega converse, instala Ollama (https://ollama.com) y repite: ./instalar.sh -vega"; exit 1; }
  ollama pull "$MODELO"
fi
di "Listo. Para jugar:"
echo "  \"$D/doom.sh\""
