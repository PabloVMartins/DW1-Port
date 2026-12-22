#!/bin/sh
# Builds static SDL3 for Windows (i686) without two parts the game does not use and that
# heuristic-detection antivirus associates with malicious programs:
#   - process API (CreateProcessW): the game does not open other programs
#   - global keyboard hook (SetWindowsHookExW, used only to trap Alt+Tab)
# uso: tools/sdl_slim.sh <fonte_da_SDL3> <prefixo_de_instalacao>
set -e
SRC=$1; PREFIX=$2
W=$(mktemp -d)
cp -r "$SRC" "$W/sdl"
cd "$W/sdl"
python3 - <<'PY'
p='CMakeLists.txt';s=open(p).read()
old='''if(WINDOWS)
  sdl_glob_sources(
    "${SDL3_SOURCE_DIR}/src/process/windows/*.c"
    "${SDL3_SOURCE_DIR}/src/process/windows/*.h"
  )
  set(SDL_PROCESS_WINDOWS 1)
  set(HAVE_SDL_PROCESS TRUE)
elseif(NOT ANDROID)'''
assert old in s, 'the process block changed in this SDL version'
s=s.replace(old,'if(WINDOWS)\n  # DW1-Port: no process API\nelseif(NOT ANDROID)',1)
open(p,'w').write(s)
p='src/video/windows/SDL_windowswindow.c';s=open(p).read()
old='data->keyboard_hook = SetWindowsHookEx(WH_KEYBOARD_LL, WIN_KeyboardHookProc, module, 0);'
assert old in s; s=s.replace(old,'data->keyboard_hook = NULL; /* DW1-Port: no global keyboard hook */',1); open(p,'w').write(s)
PY
cmake -S . -B b -G Ninja -DCMAKE_TOOLCHAIN_FILE=build-scripts/cmake-toolchain-mingw64-i686.cmake \
  -DCMAKE_BUILD_TYPE=Release -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST_LIBRARY=OFF -DSDL_TESTS=OFF \
  -DSDL_EXAMPLES=OFF -DCMAKE_INSTALL_PREFIX="$PREFIX" >/dev/null
cmake --build b -j"$(nproc)" >/dev/null
cmake --install b >/dev/null
rm -rf "$W"
echo "slim SDL in $PREFIX"
