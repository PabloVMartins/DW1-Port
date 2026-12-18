#!/bin/sh
# Gera o instalador do Windows (NSIS) a partir do repositorio.
# uso: tools/build_installer.sh <pasta_do_decomp> <sdl3_prefix_i686> <saida.exe> [icone.ico]
# Sem icone, usa o icone do port (installer/DigimonWorld.ico, recorte da arte em installer/arte).
set -e
DECOMP=$1; SDL=$2; OUT=$3; ICON=${4:-$(cd "$(dirname "$0")/.." && pwd)/installer/DigimonWorld.ico}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
VNUM=$(sed -n 's/^#define DW_VERSAO "\(.*\)"/\1/p' "$ROOT/src/platform/version.h" | awk -F. '{printf "%d.%d.%d.0", $1, $2, $3}')
WORK=$(mktemp -d)
DW_ICON="$ICON" "$ROOT/tools/build_game.sh" "$DECOMP" auto "$WORK/DigimonWorld_full.exe" win "$SDL"
mkdir -p "$WORK/stage"
cp "$WORK/DigimonWorld_full.exe" "$WORK/stage/DigimonWorld.exe"
i686-w64-mingw32-strip "$WORK/stage/DigimonWorld.exe"
cp "$ROOT/installer/LEIA-ME.txt" "$ROOT/installer/Jogar gravando para depuracao.bat" "$ROOT/installer/LICENCA-dw1horizon.txt" "$WORK/stage/"
if [ -n "$ICON" ]; then
  makensis -V2 -DVERSAO_NUM="$VNUM" -DORIGEM="$WORK/stage" -DICONE="$ICON" -DSAIDA="$OUT" "$ROOT/installer/DigimonWorld.nsi"
else
  makensis -V2 -DVERSAO_NUM="$VNUM" -DORIGEM="$WORK/stage" -DSAIDA="$OUT" "$ROOT/installer/DigimonWorld.nsi"
fi
echo "instalador: $OUT"
