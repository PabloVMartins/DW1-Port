#!/bin/sh
# Tests the updater without the network. usage: tests/test_updater.sh
# (to try the whole update, build with DW_DEFS='-DDW_UPDATE_LIST="http://127.0.0.1:8000/releases"
#  -DDW_UPDATE_FILES="http://127.0.0.1:8000/download"' and serve the list and the .zip there)
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
cd "$T"
QJ="$ROOT/src/third_party/quickjs"
for t in quickjs libregexp libunicode dtoa; do gcc -c -O1 -w -std=gnu11 -D_GNU_SOURCE "$QJ/$t.c" -o "$t.o" & done; wait
gcc -g -fsanitize=address,undefined -Wall -Wno-format-truncation -std=gnu99 -D_GNU_SOURCE "$ROOT/tests/test_updater.c" "$ROOT/src/platform/updater.c" ./*.o -lm -lpthread -o test
python3 -I - <<'P'
import random, zipfile
random.seed(1)
words = [bytes(random.randrange(256) for _ in range(random.randrange(3, 40))) for _ in range(300)]
d = b'MZ' + b''.join(random.choice(words) for _ in range(20000)) + bytes(70000) + random.randbytes(100000)
open('setup.exe', 'wb').write(d)
for n, m in (('deflate', zipfile.ZIP_DEFLATED), ('stored', zipfile.ZIP_STORED)):
    with zipfile.ZipFile(n + '.zip', 'w', m) as z:
        z.writestr('readme.txt', 'x' * 500); z.write('setup.exe', 'Install.exe')
P
for z in deflate stored; do ./test $z.zip setup.exe "$(sha256sum $z.zip | cut -d' ' -f1)"; done
if [ $# -ge 1 ]; then   # a published .zip
  unzip -p "$1" '*.exe' > real.exe; ./test "$1" real.exe "$(sha256sum "$1" | cut -d' ' -f1)"
fi
