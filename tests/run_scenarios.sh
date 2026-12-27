#!/usr/bin/env bash
# Runs the test scenarios without a window.
# usage: tests/run_scenarios.sh <game built for Linux> <disc image> <private folder> [name...]
# With names (shell patterns, such as 'veemon*'), only those run; without, all of them. JOBS = how many at a time.
# The private folder never goes into the repository. It holds:
#   card.mcd               memory card for tests/scenarios (the first save is loaded)
#   <name>/controles.txt   optional recordings ("Play while recording"), each with its card1_start.mcd
#   species/               optional new species (made by --install-species) for tests/new_species
#   Translation/           optional translation used by those recordings
set -u
[ $# -ge 3 ] || { sed -n 2,10p "$0"; exit 2; }
GAME="$1"; DISC="$2"; PRIV="$3"
shift 3; NAMES=("$@"); JOBS="${JOBS:-$(nproc)}"
HERE="$(cd "$(dirname "$0")" && pwd)"
export DW_TRANSLATION="$PRIV/Translation"
[ -d "$DW_TRANSLATION" ] || DW_TRANSLATION="$HERE/../translations/pt-BR"
OUT="$(mktemp -d)"; n=0
run() {   # name, file, card: in the background, at most JOBS at a time
  local p ok=0
  for p in "${NAMES[@]}"; do [[ $1 == $p ]] && ok=1; done
  [ ${#NAMES[@]} -eq 0 ] || [ $ok -eq 1 ] || return 0
  while [ "$(jobs -rp | wc -l)" -ge "$JOBS" ]; do wait -n; done
  n=$((n+1)); one "$@" &
}
one() {
  local log="$OUT/$1.log" rc
  cp "$2" "$OUT/$1.txt"
  timeout 900 "$GAME" "$DISC" --frames 0 --card "$3" --replay "$OUT/$1.txt" > "$log" 2>&1; rc=$?
  # a scripted camera move that needed the safety net of patch 0027 is a failure too
  if [ $rc -eq 0 ] && grep -qa "RESULT: ok" "$log" && ! grep -qa "^\[camera\]" "$log"; then echo "OK    $1  ($(grep -a "RESULT" "$log" | sed 's/.*ok, //'))"
  else echo "FAIL  $1  (exit $rc, log: $log)"; grep -aE "^\[camera\]|FAILED|DIVERGED|unknown action|never ran|not understood" "$log" | head -5; touch "$OUT/failed"; fi
}
[ -f "$PRIV/card.mcd" ] || { echo "missing $PRIV/card.mcd"; exit 2; }
for s in "$HERE"/scenarios/*.txt; do run "$(basename "$s" .txt)" "$s" "$PRIV/card.mcd"; done
if [ -d "$PRIV/species" ]; then
  export DW_NEW_DIGIMON="$PRIV/species"
  for s in "$HERE"/new_species/*.txt; do
    for k in $(sed -n 's/^# needs: //p' "$s"); do   # species that the converter does not make
      ls -d "$PRIV/species/${k}_"* > /dev/null 2>&1 || { echo "SKIP  $(basename "$s" .txt)  (needs species $k)"; continue 2; }
    done
    run "$(basename "$s" .txt)" "$s" "$PRIV/card.mcd"
  done
  unset DW_NEW_DIGIMON
fi
for d in "$PRIV"/*/; do
  [ -f "${d}controles.txt" ] && run "$(basename "$d")" "${d}controles.txt" "${d}card1_start.mcd"
done
wait
[ $n -gt 0 ] || { echo "no scenario with that name"; exit 2; }
[ -e "$OUT/failed" ] && { echo "THERE ARE FAILURES"; exit 1; }
echo "ALL $n SCENARIOS PASSED"
