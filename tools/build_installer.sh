#!/bin/sh
# Builds the Windows installer (NSIS) from the repository.
# usage: tools/build_installer.sh <decomp_folder> <sdl3_prefix_i686> <output.exe> [icon.ico]
# Without an icon, uses the port's icon (installer/DigimonWorld.ico, cropped from the art in installer/art).
set -e
DECOMP=$1; SDL=$2; OUT=$3; ICON=${4:-$(cd "$(dirname "$0")/.." && pwd)/installer/DigimonWorld.ico}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
VNUM=$(sed -n 's/^#define DW_VERSION "\(.*\)"/\1/p' "$ROOT/src/platform/version.h" | awk -F. '{printf "%d.%d.%d.0", $1, $2, $3}')
WORK=$(mktemp -d)
DW_ICON="$ICON" "$ROOT/tools/build_game.sh" "$DECOMP" auto "$WORK/DigimonWorld_full.exe" win "$SDL"
mkdir -p "$WORK/stage"
cp "$WORK/DigimonWorld_full.exe" "$WORK/stage/DigimonWorld.exe"
i686-w64-mingw32-strip "$WORK/stage/DigimonWorld.exe"
mkdir -p "$WORK/stage/translations" "$WORK/stage/Licenses"
cp "$ROOT"/translations/pt-BR/*.txt "$WORK/stage/translations/"
cp "$ROOT/installer/README.pt-BR.txt" "$ROOT/installer/README.txt" "$WORK/stage/"
cp "$ROOT/installer/LICENSE-dw1horizon.txt" "$WORK/stage/Licenses/"
{ cat "$ROOT/converter/CREDITS.txt"; printf '\n---- quickjs-ng ----\n'; cat "$ROOT/src/third_party/quickjs/LICENSE"; printf '\n---- fflate ----\n'; cat "$ROOT/converter/lib/LICENSE-fflate.txt"; } > "$WORK/stage/Licenses/LICENSE-converter.txt"
{ printf -- '---- Archivo Black ----\n'; cat "$ROOT/assets/fonts/OFL-ArchivoBlack.txt"; printf '\n---- Poppins ----\n'; cat "$ROOT/assets/fonts/OFL-Poppins.txt"; } > "$WORK/stage/Licenses/LICENSE-fonts.txt"
if [ -n "$ICON" ]; then
  makensis -V2 -DVERSION_NUM="$VNUM" -DSOURCE="$WORK/stage" -DICON="$ICON" -DOUT="$OUT" "$ROOT/installer/DigimonWorld.nsi"
else
  makensis -V2 -DVERSION_NUM="$VNUM" -DSOURCE="$WORK/stage" -DOUT="$OUT" "$ROOT/installer/DigimonWorld.nsi"
fi
echo "installer: $OUT"
