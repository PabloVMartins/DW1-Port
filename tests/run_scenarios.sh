#!/usr/bin/env bash
# Runs the test scenarios without a window.
# usage: tests/run_scenarios.sh <game built for Linux> <disc image> <private folder>
# The private folder never goes into the repository. It holds:
#   card.mcd               memory card for tests/scenarios (the first save is loaded)
#   <name>/controles.txt   optional recordings ("Play while recording"), each with its card1_start.mcd
#   species/               optional new species (made by --install-species) for tests/new_species
#   Translation/           optional translation used by those recordings
set -u
[ $# -eq 3 ] || { sed -n 2,9p "$0"; exit 2; }
GAME="$1"; DISC="$2"; PRIV="$3"
HERE="$(cd "$(dirname "$0")" && pwd)"
export DW_TRANSLATION="$PRIV/Translation"
[ -d "$DW_TRANSLATION" ] || DW_TRANSLATION="$HERE/../translations/pt-BR"
OUT="$(mktemp -d)"; fail=0; n=0
run() {   # name, file, card
  local log="$OUT/$1.log" rc
  cp "$2" "$OUT/$1.txt"
  timeout 900 "$GAME" "$DISC" --frames 0 --card "$3" --replay "$OUT/$1.txt" > "$log" 2>&1; rc=$?
  n=$((n+1))
  # a scripted camera move that needed the safety net of patch 0027 is a failure too
  if [ $rc -eq 0 ] && grep -qa "RESULT: ok" "$log" && ! grep -qa "^\[camera\]" "$log"; then echo "OK    $1  ($(grep -a "RESULT" "$log" | sed 's/.*ok, //'))"
  else echo "FAIL  $1  (exit $rc, log: $log)"; grep -aE "^\[camera\]|FAILED|DIVERGED|unknown action|never ran|not understood" "$log" | head -5; fail=1; fi
}
[ -f "$PRIV/card.mcd" ] || { echo "missing $PRIV/card.mcd"; exit 2; }
for s in "$HERE"/scenarios/*.txt; do run "$(basename "$s" .txt)" "$s" "$PRIV/card.mcd"; done
if [ -d "$PRIV/species" ]; then
  export DW_NEW_DIGIMON="$PRIV/species"
  for s in "$HERE"/new_species/*.txt; do run "$(basename "$s" .txt)" "$s" "$PRIV/card.mcd"; done
  unset DW_NEW_DIGIMON
fi
for d in "$PRIV"/*/; do
  [ -f "${d}controles.txt" ] && run "$(basename "$d")" "${d}controles.txt" "${d}card1_start.mcd"
done
[ $fail -eq 0 ] && echo "ALL $n SCENARIOS PASSED" || echo "THERE ARE FAILURES"
exit $fail
