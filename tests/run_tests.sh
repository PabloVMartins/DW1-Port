#!/usr/bin/env bash
# Uso: tests/run_tests.sh <pasta_com_dwextract_e_dw_port> <pasta_temporaria>
set -u
BIN="$1"; T="$2"
HERE="$(cd "$(dirname "$0")" && pwd)"
fail=0

python3 -I "$HERE/make_test_disc.py" "$T" || exit 1

for img in test2048.iso test2352.bin; do
  echo "=== $img ==="
  rm -rf "$T/out_$img"
  "$BIN/dwextract" "$T/$img" all "$T/out_$img" || { echo "FAIL: extraction of $img"; fail=1; continue; }
  if diff -r "$T/expected" "$T/out_$img" >/dev/null; then
    echo "OK: all files identical"
  else
    echo "FAIL: differences in $img"; diff -rq "$T/expected" "$T/out_$img"; fail=1
  fi
  # case-insensitive lookup, with ;1
  "$BIN/dwextract" "$T/$img" get "bin/doo2.bin;1" "$T/get_$img.bin" >/dev/null \
    && cmp -s "$T/expected/BIN/DOO2.BIN" "$T/get_$img.bin" && echo "OK: get case-insensitive" \
    || { echo "FAIL: get"; fail=1; }
  "$BIN/dw_port" "$T/$img" | grep -E "main executable|PS-X EXE:" || { echo "FAIL: dw_port"; fail=1; }
done

echo "=== invalid file ==="
head -c 100000 /dev/urandom > "$T/lixo.bin"
"$BIN/dwextract" "$T/lixo.bin" list >/dev/null 2>&1 && { echo "FAIL: accepted garbage"; fail=1; } || echo "OK: rejected garbage"

[ $fail -eq 0 ] && echo "ALL TESTS PASSED" || echo "FAILURES"
exit $fail
