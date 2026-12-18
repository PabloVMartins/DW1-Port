#!/bin/bash
# Monta a base do port: o decomp (jype0/dw_decomp) no commit fixado pelo dw1horizon
# e, por cima, os patches do dw1horizon (felixcarmona/dw1horizon, licenca MIT) que o
# port usa: correcoes do gcc, 60 fps (tick de 20 Hz + quadros interpolados), o menu
# Lab de que o 60 fps depende (escondido pelo patch 0008 do port) e correcoes de bugs
# do jogo original; depois, as melhorias em base/.
#
# uso: tools/preparar_base.sh <pasta-destino>
# depois: tools/build_game.sh <pasta-destino> auto <saida> [linux|win] [sdl]
set -e
DEST=${1:?uso: preparar_base.sh <pasta-destino>}
PORT=$(cd "$(dirname "$0")/.." && pwd)
DECOMP_URL=https://github.com/jype0/dw_decomp.git
DECOMP_PIN=83f99c5cf11447e40be173d0e6b0922dd0f7ef7f
HZ_URL=https://github.com/felixcarmona/dw1horizon.git
HZ_PIN=412b8c020dc6a06592df9fc174a95b069b69dbe4
# linhas 1-49 de mods/patches/series (ate o "60 fps step 4") e mais estes
EXTRA="Fix-original-game-bug-clear-the-save-title-name-fiel.patch
Fix-REDUCE_MERIT-subtracts-the-value-it-set-merit-to.patch
Patch-0220-original-bug-the-Status-page-s-HAPPINESS-.patch
Patch-0231-original-bug-on-a-selection-with-no-END_S.patch
keep-bone-interpolation-in-nearest-euler-chart.patch"

HZ="$DEST.dw1horizon"
[ -d "$HZ/.git" ] || git clone -q "$HZ_URL" "$HZ"
git -C "$HZ" fetch -q origin "$HZ_PIN" 2>/dev/null || true
git -C "$HZ" checkout -q "$HZ_PIN"

[ -d "$DEST/.git" ] || git clone -q "$DECOMP_URL" "$DEST"
cd "$DEST"
git fetch -q origin "$DECOMP_PIN" 2>/dev/null || true
git checkout -q -B port-base "$DECOMP_PIN"
git submodule update -q --init external/psyq_headers
P="$HZ/mods/patches"
{ head -n 49 "$P/series"; echo "$EXTRA"; } | while read -r f; do
    [ -n "$f" ] || continue
    git -c user.name=port -c user.email=port@localhost am -q --3way "$P/$f" \
        || { git am --abort; echo "falhou: $f" >&2; exit 1; }
done
# melhorias do dw1horizon trazidas para o port (musica continua, correr no R1, velocidade
# da batalha no R2, Bonus Try justo), ja ajustadas a esta base: ficam em base/ no repositorio do port
for f in "$PORT"/base/*.patch; do
    git -c user.name=port -c user.email=port@localhost am -q --3way "$f" \
        || { git am --abort; echo "falhou: $f" >&2; exit 1; }
done
echo "base pronta em $DEST ($(git log --oneline | head -1))"
