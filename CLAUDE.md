# DW1-Port: notes for agents

Native PC port of Digimon World (PS1, USA). The game code comes from the jype0/dw_decomp decompilation
(a separate clone) and is compiled as a 32-bit program together with the port's libraries.

## Rules
- Never commit anything from the game: disc images, `SLUS_*`, `.dat`, memory cards, extracted textures
  or original text, Sony headers. Translation files hold only ids and translated text.
- Code, comments, documentation and commit messages in English. `README.pt-BR.md` follows `README.md`.
- Work on `fix/...` or `feat/...` branches; `main` only changes through pull requests.
- Change `DW_VERSION` (`src/platform/version.h` and `installer/DigimonWorld.nsi`) only for a release.
- Once a task is merged, delete everything that was used only to test it: builds and their `.obj` folders, worktrees,
  test installs, generated species, screenshots, logs. Keep what other work still uses (toolchain, `base`, test card,
  scripts), and the player's own game and saves. Check first that no uncommitted work is lost.
- Do not back up the executable of `game/`: git can rebuild any version. Replace `DigimonWorld.exe` directly; keep a second
  one there only while two tasks are being worked on at the same time and both need a test, and delete it afterwards.

## Where a change goes
- `src/`: the port itself (`gpu`, `gte`, `gs`, `spu`, `disc`, `platform`, `ui`).
- `patches/NNNN-*.patch`: changes to the decomp sources, applied in order to a copy at build time.
  First line `# port: why`; no timestamps in the `---`/`+++` lines. Keep new logic in `src/` and the hook small.
- `converter/`: recipes that build the new species from the player's discs. `species.json` has the SHA-1 of the
  approved files: when a recipe changes the result, update it, and players rebuild. Only our own work goes there.
- `base/`: patches that prepare the decomp clone (`tools/prepare_base.sh`).
- `translations/`: bundled translation. `assets/`, `installer/`: icon, fonts, installer.

## Build
    tools/build_game.sh <decomp> auto <output> linux              # no window; for tests
    tools/build_game.sh <decomp> auto <output.exe> win <sdl3>     # Windows
Objects stay in `<output>.obj`; use a new output name when switching branches with other patches.
Static data must stay below 64 MB, the reach of the drawing lists (the build checks the highest address).

## Test
    tests/run_scenarios.sh <linux build> <disc image> <private folder> [name...]
While working on a fix or a feature, run only the scenarios of the area it touches (and the new one). Run all of them, in a
`DW_BASE=0x1400000` build, before a release, and when a change reaches shared code (`src/gpu`, `src/gte`, timing, memory, saves).
Build once with `DW_BASE=0x1400000` before `tools/build_game.sh` too: the data then lies above 16 MB, as on Windows, and
code that keeps only 24 bits of an address fails there (scenario `mega_evolutions`: the voice after an evolution).
The converter: `<linux build> --install-species <dw1> <rumble arena> <card battle> <world 2> <folder>` (checks its own result).
See `docs/RECORDINGS.md` for recordings, replays and scenarios. A bug fix should come with a scenario
that fails without it. Useful variables: `DW_SNAP=N`, `DW_SNAP_FROM=F` (a picture every N frames),
`DW_TRANSLATION=<folder>`. Sound, controllers, the graphics card and the installer need a test on Windows.

## Pitfalls
- 60 fps: a game tick (20 per second) is drawn up to 3 times. Draw in render functions, not in the tick.
  Each tick is first drawn once without being shown; `src/platform/tween.c` then moves the primitives of
  each object between the previous tick and this one. Static 3D scenery must stay out (patch 0038).
- Widescreen: the margins are 53 pixels on each side. Only world drawing reaches them
  (`ws_world` in `src/gpu/gpu.c`); mark other drawing with `dw_hud_begin(2)` / `dw_hud_end()`.
