#!/bin/sh
# Compila o jogo inteiro (decomp + bibliotecas do port) num executavel de 32 bits.
# uso: tools/build_game.sh <pasta_do_decomp> <headers_psyq|auto> <saida> [linux|win] [sdl3_prefix]
#  - <headers_psyq>: pasta com libgpu.h, libgte.h, libgs.h... (sem os .h de libc nem sys/);
#    "auto" monta essa pasta a partir do submodulo external/psyq_headers do decomp
#  - linux: gcc -m32 (sem janela se sdl3_prefix vazio); win: i686-w64-mingw32-gcc
set -e
DECOMP=$1; PSYQ=$2; OUT=$3; TARGET=${4:-linux}; SDL=$5
ROOT=$(cd "$(dirname "$0")/.." && pwd)
# macros GTE: geradas a partir do inline_n.h do decomp (nao ficam no repositorio)
if [ ! -f "$ROOT/src/gte/gte_macros.h" ] || [ "$DECOMP/include/gcc/inline_n.h" -nt "$ROOT/src/gte/gte_macros.h" ]; then
  python3 "$ROOT/tools/gen_gte_macros.py" "$DECOMP/include/gcc/inline_n.h" "$ROOT/src/gte/gte_macros.h"
fi
OBJ=${OUT}.obj; mkdir -p "$OBJ"
if [ "$PSYQ" = auto ]; then
  PSYQ="$OBJ/psyq"; mkdir -p "$PSYQ"
  for h in asm.h convert.h fs.h gtemac.h gtenom.h gtereg.h inline_a.h inline_c.h inline_o.h kernel.h libapi.h libcd.h libcomb.h libds.h libetc.h libgpu.h libgs.h libgte.h libgun.h libmath.h libmcrd.h libpress.h libsio.h libsn.h libsnd.h libspu.h libtap.h mwinline.h qsort.h r3000.h romio.h; do
    cp "$DECOMP/external/psyq_headers/mw_lib41/include/$h" "$PSYQ/" || { echo "falta $h: rode 'git submodule update --init external/psyq_headers' no decomp" >&2; exit 1; }
  done
  mkdir -p "$PSYQ/sys"   # sys/types.h fica de fora: o port usa o proprio (src/compat/sys)
  for h in errno.h fcntl.h file.h ioctl.h; do cp "$DECOMP/external/psyq_headers/mw_lib41/include/sys/$h" "$PSYQ/sys/"; done
fi
if [ "$TARGET" = win ]; then
  CC=i686-w64-mingw32-gcc
  LDX="-mwindows -Wl,--image-base=0x400000 -Wl,--disable-dynamicbase -Wl,--large-address-aware -static"
  U=_
  # MinGW usa por padrao o layout de bitfields da Microsoft (GsOT_TAG viraria 8 bytes)
  CFX="-mno-ms-bitfields"
else
  CC="gcc -m32"
  LDX="-static -Wl,-Ttext-segment=0x400000"
  # DW_DIN=1: ligacao dinamica (testes do desenho na placa com o Mesa do sistema)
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
# 1) codigo do jogo (todas as fontes US, menos a inicializacao MIPS)
# recompila tudo quando as opcoes de compilacao mudam
if [ "$(cat "$OBJ/.flags" 2>/dev/null)" != "$CC $CF" ]; then
  find "$OBJ" -name '*.o' -delete
  echo "$CC $CF" > "$OBJ/.flags"
fi
# correcoes do port aplicadas a uma copia das fontes do decomp (patches/*.patch)
PATCHED="$OBJ/patched"
rm -rf "$PATCHED"; mkdir -p "$PATCHED"
for pt in "$ROOT"/patches/*.patch; do
  [ -f "$pt" ] || continue
  for f in $(grep '^+++ b/' "$pt" | sed 's|^+++ b/||'); do
    [ -f "$PATCHED/$f" ] || { mkdir -p "$PATCHED/$(dirname $f)"; cp "$DECOMP/$f" "$PATCHED/$f"; }
  done
  # "# pular-se: <arquivo> <texto>": a correcao ja existe nas fontes quando o texto aparece
  skip=$(sed -n 's/^# pular-se: //p' "$pt" | head -1)
  if [ -n "$skip" ] && grep -qF "${skip#* }" "$DECOMP/${skip%% *}" 2>/dev/null; then echo "patch substituido: $(basename "$pt")"; continue; fi
  # ja contido nas fontes (ex.: a mesma correcao veio de outro conjunto de patches)? pula
  if patch -s -p1 -R --dry-run -d "$PATCHED" < "$pt" >/dev/null 2>&1; then echo "patch ja aplicado: $(basename "$pt")"; continue; fi
  patch -s -p1 -d "$PATCHED" < "$pt" || { echo "patch falhou: $pt" >&2; exit 1; }
done
# Windows i686: simbolos C levam "_" na frente; os apelidos em asm (.globl/.set) do decomp precisam dele
if [ "$TARGET" = win ]; then
  for f in $(cd "$DECOMP" && grep -rl '__asm__(".globl' src --include=*.c); do
    [ -f "$PATCHED/$f" ] || { mkdir -p "$PATCHED/$(dirname $f)"; cp "$DECOMP/$f" "$PATCHED/$f"; }
    sed -i -E 's/\.globl ([A-Za-z][A-Za-z0-9_]*)/.globl _\1/; s/\.set ([A-Za-z][A-Za-z0-9_]*), ([A-Za-z][A-Za-z0-9_]*)/.set _\1, _\2/' "$PATCHED/$f"
  done
fi
n=0
GENI=""
if [ -f "$DECOMP/mk/version/us.mk" ]; then
  # decomp novo: lista de fontes da versao US em mk/version/us.mk e textos em text/*.yaml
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
  echo "base antiga do decomp: monte a base com tools/preparar_base.sh" >&2
  exit 1
fi
for f in $LIST; do
  case $f in *_bss_*) case $f in *_bss_us.c) ;; *) continue;; esac;; esac
  o="$OBJ/$(echo $f | tr / _ | sed 's/\.c$/.o/')"
  src="$DECOMP/$f"; [ -f "$PATCHED/$f" ] && src="$PATCHED/$f"
  if [ ! -f "$o" ] || [ "$src" -nt "$o" ] || [ "$PATCHED/$f" -nt "$o" ]; then
    (cd "$DECOMP" && $CC -c $CF -Dmain=dw_game_main -include "$ROOT/src/compat/dw_prelude.h" \
      -I"$ROOT/src/compat" -I"$PSYQ" -Iinclude $GENI -I"$DECOMP/$(dirname $f)" -I"$DECOMP/../gen" "$src" -o "$o")
  fi
  n=$((n+1))
done
echo "jogo: $n arquivos"
# painel de trapacas (lado do jogo): compilado com o decomp, mas com literais UTF-8
tj="$OBJ/zz_trapacas_jogo.o"
if [ ! -f "$tj" ] || [ "$ROOT/src/platform/trapacas_jogo.c" -nt "$tj" ] || [ "$ROOT/src/platform/trapacas.h" -nt "$tj" ]; then
  (cd "$DECOMP" && $CC -c $(echo "$CF" | sed "s/CP932/UTF-8/") -include "$ROOT/src/compat/dw_prelude.h" \
    -I"$ROOT/src/compat" -I"$ROOT/src/platform" -I"$PSYQ" -Iinclude $GENI "$ROOT/src/platform/trapacas_jogo.c" -o "$tj") || exit 1
fi
# new Digimon (outside the disc): uses the tables of the game
tj="$OBJ/zz_new_digimon.o"
if [ ! -f "$tj" ] || [ "$ROOT/src/platform/new_digimon.c" -nt "$tj" ] || [ "$ROOT/src/platform/new_digimon.h" -nt "$tj" ] || [ "$DECOMP/include/dw/ids.h" -nt "$tj" ]; then
  (cd "$DECOMP" && $CC -c $(echo "$CF" | sed "s/CP932/UTF-8/") -include "$ROOT/src/compat/dw_prelude.h" \
    -I"$ROOT/src/compat" -I"$ROOT/src/platform" -I"$PSYQ" -Iinclude $GENI "$ROOT/src/platform/new_digimon.c" -o "$tj") || exit 1
fi
# enderecos de carga dos overlays no PS1 (config/us/overlay.ld do decomp)
for o in btl:80052AE0 std:80052AE0 vs:80052AE0 kar:80053800 eab:80060000 endi:80060000 evl:80060000 \
         doo2:80070000 fish:80070000 murd:8007C000 dooa:80080000 dget:80080800 mov:80010000 \
         trn:80088800 trn2:80088800; do
  LDX="$LDX -Wl,--defsym=${U}${o%%:*}_START=0x${o##*:}"
done
# fontes do menu inicial embutidas (assets/fonts)
python3 "$ROOT/tools/embed_fonts.py" "$OBJ/fonts_data.c"
# 2) bibliotecas do port
python3 "$ROOT/tools/gen_menu_strings.py" "$OBJ/gen/text" "$OBJ/menu_strings.c"
PSRC="src/gs/*.c src/gte/gte.c src/gte/libgte_math.c src/gpu/libgpu_api.c src/gpu/gpu.c \
      src/platform/psx_cd.c src/platform/psx_sys.c src/platform/psx_pad.c src/platform/psx_stubs.c src/platform/psx_card.c src/platform/psx_snd.c src/platform/psx_movie.c src/platform/install.c src/platform/textos.c src/platform/textos_menu.c $OBJ/menu_strings.c src/platform/fatal_msg.c src/platform/config.c src/platform/png_write.c src/ui/launcher_sdl.c src/spu/spu.c \
      src/platform/game_main.c src/platform/psx_ram.c src/platform/nullpage.c src/psx/psx_mem.c src/psx/mips.c src/disc/disc.c"
[ -n "$SDL" ] && PSRC="$PSRC src/platform/present.c src/ui/ui.c $OBJ/fonts_data.c"
cd "$ROOT"
# icone do executavel (Windows): DW_ICON=arquivo.ico; sem ele, o icone do port (installer/DigimonWorld.ico)
[ -z "$DW_ICON" ] && DW_ICON="$ROOT/installer/DigimonWorld.ico"
RES=""
if [ "$TARGET" = win ]; then
  # manifesto (visual moderno dos controles da janela de configuracoes) + icone opcional
  # fora de $OBJ/*.o (senao entraria duas vezes no link)
  mkdir -p "$OBJ/res"; rm -f "$OBJ"/*.res.o
  cp "$ROOT/src/platform/DigimonWorld.manifest" "$OBJ/res/app.manifest"
  : > "$OBJ/res/recursos.rc"
  if [ -n "$DW_ICON" ] && [ -f "$DW_ICON" ]; then printf '1 ICON "%s"\n' "$DW_ICON" >> "$OBJ/res/recursos.rc"; fi
  printf '1 24 "%s"\n' "$OBJ/res/app.manifest" >> "$OBJ/res/recursos.rc"
  # informacoes de versao (Propriedades > Detalhes): executavel sem identificacao algum
  # antivirus trata como suspeito
  VER=$(sed -n 's/^#define DW_VERSAO "\(.*\)"/\1/p' "$ROOT/src/platform/version.h")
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
      VALUE "CompanyName", "Projeto DW1-Port (fan project, sem fins comerciais)"
      VALUE "FileDescription", "Digimon World - port nativo para Windows"
      VALUE "FileVersion", "$VER"
      VALUE "InternalName", "DigimonWorld"
      VALUE "LegalCopyright", "Codigo do port: projeto aberto. Os dados do jogo vem do disco do usuario."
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
# decomp com o 60 fps do Horizon (logica a 20 Hz, desenho interpolado pelo proprio jogo)
$CC $CF -O2 -fexec-charset=UTF-8 $SDLF -Isrc/compat -I"$PSYQ" -Isrc/gte -Isrc/gpu $PSRC "$OBJ"/*.o $RES $LDX $SDLL -lm -lpthread -o "$OUT"
# todos os dados precisam ficar abaixo de 16 MB (enderecos de 24 bits nas primitivas)
NM=nm; [ "$TARGET" = win ] && NM=i686-w64-mingw32-nm
MAXA=$($NM "$OUT" | awk '$2 ~ /^[bBdD]$/ {print $1}' | sort | tail -1)
if [ $((0x$MAXA)) -ge $((0x1000000)) ]; then
  echo "ERRO: dados acima de 16 MB (0x$MAXA); reduza buffers estaticos do host" >&2; exit 1
fi
echo "ok: $OUT (maior endereco de dados 0x$MAXA)"
