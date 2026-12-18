#!/bin/sh
# Compila a SDL3 estatica para o Windows (i686) sem tres partes que o jogo nao usa e que
# antivirus de deteccao heuristica associam a programas maliciosos:
#   - API de processos (CreateProcessW): o jogo nao abre outros programas
#   - SDL_OpenURL (ShellExecuteW): o jogo nao abre links
#   - gancho global de teclado (SetWindowsHookExW, usado so para prender o Alt+Tab)
# uso: tools/sdl_enxuta.sh <fonte_da_SDL3> <prefixo_de_instalacao>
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
assert old in s, 'trecho do processo mudou nesta versao da SDL'
s=s.replace(old,'if(WINDOWS)\n  # DW1-Port: sem API de processos\nelseif(NOT ANDROID)',1)
open(p,'w').write(s)
p='src/misc/windows/SDL_sysurl.c';s=open(p).read()
old='rc = ShellExecuteW(NULL, L"open", wurl, NULL, NULL, SW_SHOWNORMAL);'
assert old in s; s=s.replace(old,'rc = 0; /* DW1-Port: sem abrir links */',1); open(p,'w').write(s)
p='src/video/windows/SDL_windowswindow.c';s=open(p).read()
old='data->keyboard_hook = SetWindowsHookEx(WH_KEYBOARD_LL, WIN_KeyboardHookProc, module, 0);'
assert old in s; s=s.replace(old,'data->keyboard_hook = NULL; /* DW1-Port: sem gancho global de teclado */',1); open(p,'w').write(s)
PY
cmake -S . -B b -G Ninja -DCMAKE_TOOLCHAIN_FILE=build-scripts/cmake-toolchain-mingw64-i686.cmake \
  -DCMAKE_BUILD_TYPE=Release -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST_LIBRARY=OFF -DSDL_TESTS=OFF \
  -DSDL_EXAMPLES=OFF -DCMAKE_INSTALL_PREFIX="$PREFIX" >/dev/null
cmake --build b -j"$(nproc)" >/dev/null
cmake --install b >/dev/null
rm -rf "$W"
echo "SDL enxuta em $PREFIX"
