#!/bin/sh
# Builds the whole game (decomp + the port's libraries) into a 32-bit executable.
# usage: tools/build_game.sh <decomp_folder> <psyq_headers|auto> <output> [linux|win] [sdl3_prefix]
#  - <psyq_headers>: folder with libgpu.h, libgte.h, libgs.h... (without the libc .h or sys/);
#    "auto" assembles that folder from the decomp's external/psyq_headers submodule
#  - linux: gcc -m32 (no window if sdl3_prefix is empty); win: i686-w64-mingw32-gcc
set -e
DECOMP=$1; PSYQ=$2; OUT=$3; TARGET=${4:-linux}; SDL=$5
ROOT=$(cd "$(dirname "$0")/.." && pwd)
# GTE macros: generated from the decomp's inline_n.h (not kept in the repository)
if [ ! -f "$ROOT/src/gte/gte_macros.h" ] || [ "$DECOMP/include/gcc/inline_n.h" -nt "$ROOT/src/gte/gte_macros.h" ]; then
  python3 "$ROOT/tools/gen_gte_macros.py" "$DECOMP/include/gcc/inline_n.h" "$ROOT/src/gte/gte_macros.h"
fi
OBJ=${OUT}.obj; mkdir -p "$OBJ"
if [ "$PSYQ" = auto ]; then
  PSYQ="$OBJ/psyq"; mkdir -p "$PSYQ"
  for h in asm.h convert.h fs.h gtemac.h gtenom.h gtereg.h inline_a.h inline_c.h inline_o.h kernel.h libapi.h libcd.h libcomb.h libds.h libetc.h libgpu.h libgs.h libgte.h libgun.h libmath.h libmcrd.h libpress.h libsio.h libsn.h libsnd.h libspu.h libtap.h mwinline.h qsort.h r3000.h romio.h; do
    cp "$DECOMP/external/psyq_headers/mw_lib41/include/$h" "$PSYQ/" || { echo "falta $h: rode 'git submodule update --init external/psyq_headers' no decomp" >&2; exit 1; }
  done
  mkdir -p "$PSYQ/sys"   # sys/types.h is left out: the port uses its own (src/compat/sys)
  for h in errno.h fcntl.h file.h ioctl.h; do cp "$DECOMP/external/psyq_headers/mw_lib41/include/sys/$h" "$PSYQ/sys/"; done
fi
if [ "$TARGET" = win ]; then
  CC=i686-w64-mingw32-gcc
  LDX="-mwindows -lwinhttp -Wl,--image-base=0x400000 -Wl,--disable-dynamicbase -Wl,--large-address-aware -static"
  U=_
  # MinGW uses Microsoft's bitfield layout by default (GsOT_TAG would become 8 bytes)
  CFX="-mno-ms-bitfields"
else
  CC="gcc -m32"
  # DW_BASE: a higher address (0x1400000) shows what only works in the first 16 MB, as the PS1 did
  LDX="-static -Wl,-Ttext-segment=${DW_BASE:-0x400000}"
  # DW_DIN=1: dynamic linking (tests of drawing on the card with the system Mesa)
  [ -n "$DW_DIN" ] && LDX="-no-pie -Wl,-Ttext-segment=0x400000 -ldl"
  U=
fi
CF="$CFX -O1 -g -w -std=gnu99 -fno-strict-aliasing -fno-common -fno-toplevel-reorder -fno-pic -fno-stack-protector -U_FORTIFY_SOURCE -DLANGUAGE_C -DVERSION_US -finput-charset=UTF-8 -fexec-charset=CP932"
SDLF=""; SDLL=""
if [ -n "$SDL" ]; then
  SDLF="-DDW_HAVE_SDL3 -I$SDL/include"
  if [ "$TARGET" = win ]; then
    SDLL="-L$SDL/lib -lSDL3 -lgdi32 -luser32 -lwinmm -limm32 -lole32 -loleaut32 -lversion -lsetupapi -lshell32 -ladvapi32 -luuid -lcfgmgr32 -lcomctl32"
  else
    SDLL="-L$SDL/lib -lSDL3 -lpthread -ldl -lm"
  fi
fi
# 1) game code (all US sources, except the MIPS startup)
# recompiles everything when the compile options change
if [ "$(cat "$OBJ/.flags" 2>/dev/null)" != "$CC $CF" ]; then
  find "$OBJ" -name '*.o' -delete
  echo "$CC $CF" > "$OBJ/.flags"
fi
# port fixes applied to a copy of the decomp sources (patches/*.patch)
PATCHED="$OBJ/patched"
rm -rf "$PATCHED"; mkdir -p "$PATCHED"
for pt in "$ROOT"/patches/*.patch; do
  [ -f "$pt" ] || continue
  for f in $(grep '^+++ b/' "$pt" | sed 's|^+++ b/||'); do
    [ -f "$PATCHED/$f" ] || { mkdir -p "$PATCHED/$(dirname $f)"; cp "$DECOMP/$f" "$PATCHED/$f"; }
  done
  # "# skip-if: <file> <text>": the fix already exists in the sources when the text appears
  skip=$(sed -n 's/^# skip-if: //p' "$pt" | head -1)
  if [ -n "$skip" ] && grep -qF "${skip#* }" "$DECOMP/${skip%% *}" 2>/dev/null; then echo "patch substituido: $(basename "$pt")"; continue; fi
  # already in the sources (e.g. the same fix came from another set of patches)? skip
  if patch -s -p1 -R --dry-run -d "$PATCHED" < "$pt" >/dev/null 2>&1; then echo "patch already applied: $(basename "$pt")"; continue; fi
  patch -s -p1 -d "$PATCHED" < "$pt" || { echo "patch falhou: $pt" >&2; exit 1; }
done
# Windows i686: C symbols get a leading "_"; the decomp's asm aliases (.globl/.set) need it
if [ "$TARGET" = win ]; then
  for f in $(cd "$DECOMP" && grep -rl '__asm__(".globl' src --include=*.c); do
    [ -f "$PATCHED/$f" ] || { mkdir -p "$PATCHED/$(dirname $f)"; cp "$DECOMP/$f" "$PATCHED/$f"; }
    sed -i -E 's/\.globl ([A-Za-z][A-Za-z0-9_]*)/.globl _\1/; s/\.set ([A-Za-z][A-Za-z0-9_]*), ([A-Za-z][A-Za-z0-9_]*)/.set _\1, _\2/' "$PATCHED/$f"
  done
fi
n=0
GENI=""
if [ -f "$DECOMP/mk/version/us.mk" ]; then
  # new decomp: US source list in mk/version/us.mk and texts in text/*.yaml
  LIST=$(python3 - "$DECOMP/mk/version/us.mk" <<'PY'
import re,sys
t=open(sys.argv[1]).read().replace('\\\n',' ')
out=[]
for m in re.finditer(r'^([A-Z0-9_]+)_C_SRC\s*:?=\s*(.*)$', t, re.M):
    out += [w for w in m.group(2).split() if w.endswith('.c') and '_psstart' not in w]
print('\n'.join(out))
PY
)
  mkdir -p "$OBJ/gen"; GENI="-I$OBJ/gen"
  for y in $(cd "$DECOMP" && find text -mindepth 2 -name '*.yaml'); do
    h="$OBJ/gen/${y%.yaml}.h"; mkdir -p "$(dirname "$h")"
    if [ ! -f "$h" ] || [ "$DECOMP/$y" -nt "$h" ]; then (cd "$DECOMP" && python3 tools/gen_text.py us "$y" "$h"); fi
  done
else
  echo "old decomp base: assemble the base with tools/prepare_base.sh" >&2
  exit 1
fi
for f in $LIST; do
  case $f in *_bss_*) case $f in *_bss_us.c) ;; *) continue;; esac;; esac
  o="$OBJ/$(echo $f | tr / _ | sed 's/\.c$/.o/')"
  src="$DECOMP/$f"; [ -f "$PATCHED/$f" ] && src="$PATCHED/$f"
  if [ ! -f "$o" ] || [ "$src" -nt "$o" ] || [ "$PATCHED/$f" -nt "$o" ]; then
    (cd "$DECOMP" && $CC -c $CF -Dmain=dw_game_main -include "$ROOT/src/compat/dw_prelude.h" \
      -I"$PATCHED/include" -I"$ROOT/src/compat" -I"$PSYQ" -Iinclude $GENI -I"$DECOMP/$(dirname $f)" -I"$DECOMP/../gen" "$src" -o "$o")
  fi
  n=$((n+1))
done
echo "game: $n files"
# test panel (game side): compiled with the decomp, but with UTF-8 literals
# and the port's own parts that use the tables of the game
for t in test_panel_game evolution_tree care_anims species_icons evolution_chart status_screen menu_pages new_digimon finishers buy_amount; do
  tj="$OBJ/zz_$t.o"
  (cd "$DECOMP" && $CC -c $(echo "$CF" | sed "s/CP932/UTF-8/") -include "$ROOT/src/compat/dw_prelude.h" \
    -I"$PATCHED/include" -I"$ROOT/src/compat" -I"$ROOT/src/platform" -I"$PSYQ" -Iinclude $GENI "$ROOT/src/platform/$t.c" -o "$tj") || exit 1
done
# load addresses of the overlays on the PS1 (config/us/overlay.ld of the decomp)
for o in btl:80052AE0 std:80052AE0 vs:80052AE0 kar:80053800 eab:80060000 endi:80060000 evl:80060000 \
         doo2:80070000 fish:80070000 murd:8007C000 dooa:80080000 dget:80080800 mov:80010000 \
         trn:80088800 trn2:80088800; do
  LDX="$LDX -Wl,--defsym=${U}${o%%:*}_START=0x${o##*:}"
done
# fontes do menu inicial embutidas (assets/fonts)
python3 "$ROOT/tools/embed_fonts.py" "$OBJ/fonts_data.c"
# 2) bibliotecas do port
python3 "$ROOT/tools/gen_menu_strings.py" "$OBJ/gen/text" "$OBJ/menu_strings.c"
# first screens of the Ascension mode (2 MB: only when they change)
TA="$OBJ/title_art_data.o"
if [ ! -f "$TA" ] || [ -n "$(find "$ROOT/assets" "$ROOT/tools/embed_title_art.py" -newer "$TA" -type f | head -1)" ]; then
  python3 "$ROOT/tools/embed_title_art.py" "$OBJ/title_art_data.c"
  $CC -c $CFX -w -I"$ROOT/src/gpu" "$OBJ/title_art_data.c" -o "$TA"
fi
# converter of the new species: embedded scripts and the JavaScript engine
python3 "$ROOT/tools/embed_converter.py" "$OBJ/converter_data.c"
QJ="$ROOT/src/third_party/quickjs"
for t in quickjs libregexp libunicode dtoa; do   # double precision with SSE2: the same result on every system
  o="$OBJ/qjs_$t.o"
  [ -f "$o" ] && [ "$o" -nt "$QJ/$t.c" ] || $CC -c $CFX -O2 -w -std=gnu11 -msse2 -mfpmath=sse -fno-pic -D_GNU_SOURCE -idirafter "/usr/include/$(gcc -print-multiarch)" "$QJ/$t.c" -o "$o"
done
PSRC="src/gs/*.c src/gte/gte.c src/gte/libgte_math.c src/gpu/libgpu_api.c src/gpu/gpu.c \
      src/platform/psx_cd.c src/platform/psx_sys.c src/platform/psx_pad.c src/platform/psx_stubs.c src/platform/psx_card.c src/platform/psx_snd.c src/platform/psx_movie.c src/platform/install.c src/platform/converter.c src/platform/updater.c $OBJ/converter_data.c src/platform/texts.c src/platform/menu_texts.c src/platform/label_patch.c $OBJ/menu_strings.c src/platform/fatal_msg.c src/platform/config.c src/platform/png_write.c src/platform/tween.c src/ui/launcher_sdl.c src/spu/spu.c \
      src/platform/game_main.c src/platform/recording.c src/platform/world_objects.c src/platform/title_art.c src/platform/psx_ram.c src/platform/nullpage.c src/platform/watchdog.c src/psx/psx_mem.c src/psx/mips.c src/disc/disc.c"
[ -n "$SDL" ] && PSRC="$PSRC src/platform/present.c src/platform/settings.c src/ui/ui.c $OBJ/fonts_data.c"
cd "$ROOT"
# executable icon (Windows): DW_ICON=file.ico; without it, the port's icon (installer/DigimonWorld.ico)
[ -z "$DW_ICON" ] && DW_ICON="$ROOT/installer/DigimonWorld.ico"
RES=""
if [ "$TARGET" = win ]; then
  # manifest (modern look of the settings window controls) + optional icon
  # outside $OBJ/*.o (otherwise it would be linked twice)
  mkdir -p "$OBJ/res"; rm -f "$OBJ"/*.res.o
  cp "$ROOT/src/platform/DigimonWorld.manifest" "$OBJ/res/app.manifest"
  : > "$OBJ/res/recursos.rc"
  if [ -n "$DW_ICON" ] && [ -f "$DW_ICON" ]; then printf '1 ICON "%s"\n' "$DW_ICON" >> "$OBJ/res/recursos.rc"; fi
  printf '1 24 "%s"\n' "$OBJ/res/app.manifest" >> "$OBJ/res/recursos.rc"
  # version info (Properties > Details): an executable with no identification at all
  # antivirus treats as suspicious
  VER=$(sed -n 's/^#define DW_VERSION "\(.*\)"/\1/p' "$ROOT/src/platform/version.h")
  VN=$(echo "$VER" | awk -F. '{printf "%d,%d,%d,0", $1, $2, $3}')
  cat >> "$OBJ/res/recursos.rc" <<RC
1 VERSIONINFO
FILEVERSION $VN
PRODUCTVERSION $VN
FILEOS 0x40004
FILETYPE 0x1
BEGIN
  BLOCK "StringFileInfo"
  BEGIN
    BLOCK "041604B0"
    BEGIN
      VALUE "CompanyName", "DW1-Port project (fan project, non-commercial)"
      VALUE "FileDescription", "Digimon World - native port for Windows"
      VALUE "FileVersion", "$VER"
      VALUE "InternalName", "DigimonWorld"
      VALUE "LegalCopyright", "Port code: open project. The game data comes from the user's disc."
      VALUE "OriginalFilename", "DigimonWorld.exe"
      VALUE "ProductName", "Digimon World (port nativo)"
      VALUE "ProductVersion", "$VER"
    END
  END
  BLOCK "VarFileInfo"
  BEGIN
    VALUE "Translation", 0x0416, 1200
  END
END
RC
  i686-w64-mingw32-windres "$OBJ/res/recursos.rc" -O coff -o "$OBJ/res/recursos.res" && RES="$OBJ/res/recursos.res"
fi
# decomp with Horizon's 60 fps (logic at 20 Hz, drawing interpolated by the game itself)
# DW_DEFS: extra options for test builds (see tests/test_updater.sh)
$CC $CF -O2 -fexec-charset=UTF-8 $DW_DEFS $SDLF -Isrc/platform -Isrc/compat -I"$PSYQ" -Isrc/gte -Isrc/gpu $PSRC "$OBJ"/*.o $RES $LDX $SDLL -lm -lpthread -o "$OUT"
# the drawing lists reach 64 MB (src/gpu/gfx_platform.h)
NM=nm; [ "$TARGET" = win ] && NM=i686-w64-mingw32-nm
MAXA=$($NM "$OUT" | awk '$2 ~ /^[bBdD]$/ {print $1}' | sort | tail -1)
if [ $((0x$MAXA)) -ge $((0x4000000)) ]; then
  echo "ERROR: data above 64 MB (0x$MAXA); reduce the host's static buffers" >&2; exit 1
fi
echo "ok: $OUT (highest data address 0x$MAXA)"
