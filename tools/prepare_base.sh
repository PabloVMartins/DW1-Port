#!/bin/bash
# Monta a base do port: o decomp (jype0/dw_decomp) no commit fixado pelo dw1horizon
# and, on top, the dw1horizon patches (felixcarmona/dw1horizon, MIT license) that the
# port uses: gcc fixes, 60 fps (20 Hz tick + interpolated frames), the Lab
# menu that 60 fps depends on (hidden by the port's patch 0008) and fixes for bugs
# of the original game; then, the improvements in base/.
#
# usage: tools/prepare_base.sh <destination-folder>
# then: tools/build_game.sh <destination-folder> auto <output> [linux|win] [sdl]
set -e
DEST=${1:?usage: prepare_base.sh <destination-folder>}
PORT=$(cd "$(dirname "$0")/.." && pwd)
DECOMP_URL=https://github.com/jype0/dw_decomp.git
DECOMP_PIN=83f99c5cf11447e40be173d0e6b0922dd0f7ef7f
HZ_URL=https://github.com/felixcarmona/dw1horizon.git
HZ_PIN=412b8c020dc6a06592df9fc174a95b069b69dbe4
# lines 1-49 of mods/patches/series (up to "60 fps step 4") plus these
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
# dw1horizon improvements brought to the port (continuous music, run with R1, battle
# speed on R2, fair Bonus Try), already adjusted to this base: they live in base/ in the port repo
for f in "$PORT"/base/*.patch; do
    git -c user.name=port -c user.email=port@localhost am -q --3way "$f" \
        || { git am --abort; echo "falhou: $f" >&2; exit 1; }
done
echo "base ready in $DEST ($(git log --oneline | head -1))"
