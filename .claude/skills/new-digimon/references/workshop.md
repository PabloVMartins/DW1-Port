# Building and testing on this computer

Everything here is outside git and may have changed: check that a path exists before relying on it.

| What | Where |
|---|---|
| Disc images | `devTools/roms` |
| Decomp clone, SDL, zig, mingw, `python3` for scripts | `D:/Downloads/DW1-Build/`: `base`, `sdl-i686`, `zig/x/ziglang/zig.exe`, `winlibs/mingw32/bin`, `shim` |
| Test card | `card.mcd` in `D:/Downloads/DW1-Build/test/priv` |
| Scripts of Tailmon | `D:/Downloads/DW1-Build/scripts/species` |

The scripts were written for the folder `D:/Downloads/DW1-Build/tail` (deleted) and for species 190. Copy the ones you need to a new folder of the task,
**change the paths and the number**, and read each one before running it: some erase or overwrite files.

| Script | For |
|---|---|
| `sheet.py`, `png.py`, `big.py` | sheet of the pixel art with numbers; PNG without PIL; one picture enlarged |
| `assets.py` | PNG -> `FIGURES`, `ICON` |
| `build.sh`, `head.js`, `mk.py`, `*.body`, `run.sh`, `q.sh` | only the converter, with a `main.js` for development: a recipe in seconds, without building the game |
| `prev.js`, `view.js` | sheets of the animations from any angle |
| `tim.py`, `pc.py` | texture and its palettes |
| `vpage.py` | page to listen to candidates for the voice |
| `page.py` | puts `finais.wasm` in DigiExtrator without Node (what `montar.mjs` does) |
| `dev.js`, `dev.page.js` | drive DigiExtrator from the browser pane: sheets of frames, does it hit |
| `build_game.sh` | `tools/build_game.sh` with the changes for Windows; compare with the one in the repository first, which may have new files |

## Quick loop, then the game

1. Development converter -> pictures -> `measure.py` (skill `digimon-animations`) -> DigiExtrator. Most of the work stays here.
2. Two builds, in parallel: normal and `DW_BASE=0x1400000`. On Windows this variable only works with the adapted `build_game.sh`; with the one of the
   repository the test above 16 MB would be a second normal build.
3. `<exe> --install-species <dw1> <rumble arena> <card battle> <world 2> <folder>`: checks every SHA-1, so it also proves that the other species did not change.
4. Scenarios: private folder with `card.mcd` and `species/` (the result of step 3). Set `DW_NO_LOG=1`, or the runner finds no result and everything "fails".
   `JOBS` limits how many run at a time; with both builds together, keep the sum below the number of processors.

## Scenarios of each species

Copy the ones of `tailmon_*` / `salamon_*` and change the numbers.

| Scenario | Proves |
|---|---|
| `_from_<before>` | it evolves with its requirements, and not into a brother |
| `_figures` | the four pictures appear |
| `_training` | its own attack, and the voices loaded (`voice`, `voice_daily`) |
| `_finisher` or its name | the finisher is used and the battle ends |
| `_follows` | keeps up with the player |
| `_eats` | takes the food and is free again |

Babies: figures, and the egg for a Fresh one. A new crash or fault gets its own, which fails without the fix. Then `chart_icon_moves` and the scenarios of the
species before it. All of them before the merge, since a species touches shared tables.
An expectation that changed because of the request (YukimiBotamon's egg expected a Gabumon) is corrected; any other failure is a fault to look for.

What no scenario covers, and has to be told to the user: the HP training (push), how the sound is, a tournament.

## Installing in `game/`

Not while the game is open. Executable and the folders in `New Digimon` that changed, of the same build; delete there a voice file that the species no
longer has. No backup of the executable. Do not touch `Saves` or `DigimonWorld.ini`. Compare the folder with the result of step 3 afterwards.
