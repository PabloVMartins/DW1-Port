# DW1-Port: Digimon World (PS1) native for Windows

**English** | [Português](README.pt-BR.md)

A native Windows port of **Digimon World** for PlayStation (US version, `SLUS-01032`), built on
the [jype0/dw_decomp](https://github.com/jype0/dw_decomp) decompilation, with patches from
[dw1horizon](https://github.com/felixcarmona/dw1horizon) (60 fps and bug fixes).

The game's (decompiled) C code is compiled as a PC program. Everything that was PlayStation
hardware or a Sony library has been reimplemented here.

**This repository contains nothing from the game.** You need an image of your own disc to play.

## Status

Experimental, but playable through everything tested so far:

- graphics: PS1 GPU drawn on the graphics card (OpenGL 3.3) or in software (VRAM 1024×512,
  polygons, sprites, semi-transparency, 24-bit), with internal resolution up to 4×,
  16:9 widescreen and smooth 60 fps;
- geometry: GTE in software; libgte and libgs reimplemented and checked against the original code;
- sound: the **original** libsnd/libspu (MIPS code from the game's executable) run in an
  interpreter, on top of an emulated SPU (24 ADPCM voices, ADSR, reverb);
- STR movies (MDEC + XA audio), memory card in a `.mcd` file (emulator format),
  keyboard and controller (SDL3);
- a launcher menu (game modes, settings, disc files, saves) and a first-run install (the launcher asks for your disc and copies the data)
  from the user's disc image.

PS1 behaviours the game relies on and that the port emulates: reads and writes through null
pointers (on the PS1 address 0 is RAM), division by zero (MIPS result instead of an exception)
and fixed RAM addresses (2 MB window at `0x80000000`).

### Additions (optional, in the launcher's Settings: Game and Mods tabs)

- **Expanded evolutions:** 23 Digimon that the original game only uses as opponents can be raised
  (Tentomon, Myotismon, WaruMonzaemon...), with their own requirements, and there is a **Mega** level after
  Ultimate: Machinedramon, Phoenixmon, HerculesKabuterimon and MetalEtemon. All the original evolutions are still possible. The new ones are in
  `src/platform/evolution_tree.c`. The chart of the player menu shows all of them.
- **3D Digimon in the scenery:** Digimon the game draws as flat pictures (Punimon on the sofa in
  Jijimon's house, Tanemon and Palmon in the planters
  and Coelamon at the item stand in File City, the group of the beginning and of the ending) are shown
  with the game's own 3D models.
- **Run with R1** in the field and **battle speed x1/x2 with R2**.
- **Rare encounters:** Mamemon, MetalMamemon and Piximon show up in their maps 10% of the time, instead of 3%, until they join the city.
- **Choose the amount:** the characters that sold or traded one item at a time (Palmon, Vegiemon, the Mojyamon, the clinics, a vending machine, the prizes for merit points) ask how many.
- **Bonus Try super help** (from Vicen04).

## Playing

Run the installer (`Instalar Digimon World.exe`), then open the game. The first time, choose
the mode and open the **Files** page: paste or edit the path of the image of each disc
(`.bin`/`.cue`/`.img`/`.iso`) or use Browse, then press **Install**. Only Digimon World (US) is required. The data is copied once to `DigimonWorld.dat`; when it finishes, the button becomes **Play**.
Or run it directly with the image:

```
DigimonWorld.exe "path\Digimon World.bin" [--no-sound] [--no-videos] [--card file.mcd]
```

Debugging: the arrow beside the launcher's Play button (and the Saves tab) has **"Play while recording"**,
which saves the controls, the log and the starting memory card in the `Debug`
folder. `--record inputs.txt` records the controls frame by frame and `--replay`
replays the session, including the settings and the test panel actions, on a copy of the card
(format and test scenarios: [docs/RECORDINGS.md](docs/RECORDINGS.md)); `--debug` writes a detailed log.

### Updates

When the launcher opens, it looks at the releases of this repository. If there is a newer version, **Update** downloads the installer, checks its SHA-256 against the one GitHub publishes, installs it in the same folder and opens the launcher again. Saves, settings and game data are kept. It can be turned off in Settings > Interface (`check_updates = 0` in `DigimonWorld.ini`).

For a release to be offered, its tag must be `v<version>` and it must have the file `Install_Digimon_World_<version>.zip` with the installer inside (pre-releases count, drafts do not). The code is in `src/platform/updater.c`; `tests/test_updater.sh` tests it without the network.

### New Digimon

The launcher has three modes, chosen on the **Home** page, which also lists what each one has. **Original** plays like the PlayStation game (4:3, 1x, 20 frames per second, no additions), with the bug fixes. **Ascension** turns on every improvement (16:9, 4x, 60 fps, running, battle speed, 3D Digimon, rare encounters, choosing the amount, expanded evolutions) and adds new Digimon; the mods (Bonus Try super help and the test panel) stay off. With Ascension and Custom, the title screen and the menu after it have their own art. **Custom** appears when you change one of those options in Settings, and is kept when you switch to another mode; volume, controls, window and language do not count. The new Digimon are built from your other discs: the Files page asks for *Digimon Rumble Arena* (USA, SLUS-01404), *Digimon Digital Card Battle* (USA, SLUS-01328) and *Digimon World 2* (USA, SLUS-01193), checks them and builds the files in `New Digimon` (a few seconds). The discs are not needed afterwards, unless a new version brings more Digimon. The Ascension mode has its own memory card, `Saves/card1_expanded.mcd`, which starts as a copy of `card1.mcd`; the expanded evolutions are always on in it.

Nothing from those games comes with the port. The recipes in `converter/` hold only our own work (adjustments, animations and models of our own, pixel art) and read everything else from the discs; they run in an embedded JavaScript engine (`src/platform/converter.c`) and each file is compared with the approved one before it is saved. Without the launcher: `DigimonWorld.exe --install-species <Digimon World> <Rumble Arena> <Digital Card Battle> <Digimon World 2> <folder>`.

In the Ascension mode, species that are not on the disc are read from `New Digimon/<number>_<name>/` next to the executable, numbers 180 to 211. Each folder has the model (`.MMD`), the texture (`.TIM`), the skeleton (`*_skeleton.bin`) and a `digimon.txt` with name, size, level, techniques and which original species lends the skeleton (`body`) and the raising data (`care`). They replace nobody, show up in the test panel's Digimon list and are kept in the save. The `.MMD` can have up to 512 KB (about 100 KB on the PS1), so models do not need to be simplified. A folder with a problem is skipped and the reason is written to `New Digimon/problems.txt`; a save whose species is missing opens as Agumon. With the expanded evolutions on, they are in the evolution tree and in the chart (`from`, `to`, `req`), and each one can have a finisher of its own whose effect is drawn by the port (`src/platform/finishers.c`). A Fresh one can bring an egg of its own to the choice after a death (`egg`: one of the four eggs of the game in other colors, or with a texture and an icon of its own, `egg.tim`). The keys of `digimon.txt` are listed at the top of `src/platform/new_digimon.c`. Models come from the player's own discs and must not be committed.

### Settings in the game (F1 or Select)

Press **F1** on the keyboard or **Select** on the controller while playing to change the picture, sound, keyboard, controller and extras. Changes take effect at once and are saved in `DigimonWorld.ini`. The game keeps running but ignores its own input while the panel is open. In battle, Select keeps its original function (it shows the enemies' life bars): pause with Start first, or use L3+R3. The graphics card/processor choice, sound on/off and the language stay in the launcher.

### Test panel

Turn on **Test panel** in the launcher (Settings > Mods) or in the Extras group of F1 (`test_panel = 1` in `DigimonWorld.ini`) to get more groups in the F1 panel (keyboard, mouse and controller). They only show with a game in progress, not on the title screen. **Tab** changes group, **Up/Down** picks a row, **Left/Right** changes the value (**Shift** = big step), **Enter** runs an action. Click a number to type it. Long lists (Digimon, moves, maps, items) open a searchable picker. Groups: partner stats and care, evolution and moves, teleport and time (plus story flags), items and money. **Full chart** shows every Digimon in the chart without changing the save. **Finisher always ready** keeps the partner's finisher bar full in battles. Evolution and teleport only work in the field, outside menus and scenes. Changes apply directly to the current save.

## Building

The code is built with GCC/MinGW (tested from Linux, producing the 32-bit `.exe`).

Requirements:
- `i686-w64-mingw32-gcc` (Windows) or `gcc -m32` (Linux, for windowless tests), `python3`;
- the game base: the decomp at the commit pinned by dw1horizon, with the dw1horizon patches the
  port uses (`tools/prepare_base.sh <folder>` clones both and applies everything, including the
  headers submodule);
- static SDL3 for i686-mingw (window, audio and controller), built without the process API and
  the global keyboard hook, which the game does not use and which heuristic antivirus detection
  associates with malware:
  ```
  tools/sdl_slim.sh <SDL3_source> $PWD/sdl-i686
  ```
- NSIS (`makensis`) for the installer.

```
# game (Windows)
tools/build_game.sh <base> auto DigimonWorld.exe win <sdl-i686>
# game (Linux, no window: runs N frames and saves the screen; used by the tests)
tools/build_game.sh <base> auto game32 linux
./game32 image.bin --frames 3600 --png screen.ppm
# installer (uses the port icon, installer/DigimonWorld.ico, if none is given)
tools/build_installer.sh <base> <sdl-i686> "Instalar Digimon World.exe" [icon.ico]
```

`auto` assembles the Sony headers from the decomp submodule; `src/gte/gte_macros.h` is generated
from the decomp's `inline_n.h`. Port changes to the game code (widescreen, HUD, mods, fixes for
bugs that only show up outside the PS1) live in `patches/` and are applied to a copy of the
sources during the build (the decomp itself is not modified). Changes to the base itself
(music across screens, battle speed, run button, Bonus Try, entity slots) live in `base/` and are
applied by `tools/prepare_base.sh`.

## Layout

| Folder | Contents |
|---|---|
| `src/gpu` | software and OpenGL GPU, libgpu |
| `src/gte`, `src/gs` | GTE, libgte, libgs |
| `src/spu` | SPU (sound chip) |
| `src/psx` | PS1 memory, executable loader, MIPS interpreter |
| `src/disc` | `.bin`/`.iso` reading (ISO9660) |
| `src/platform` | `main`, CD, controller, memory card, sound, movies, window (SDL3), install |
| `src/ui` | launcher menu |
| `src/compat` | adaptations of the decomp/Sony headers |
| `base/` | patches on top of the decomp base (applied by `tools/prepare_base.sh`) |
| `converter/` | recipes that build the new Digimon from the player's discs |
| `patches/` | port changes to the game code, applied during the build |
| `installer/` | NSIS script and installer files |
| `tools/` | build scripts, disc extractor, checker against the original code |
| `tests/` | GPU, GTE, libgpu and interpreter tests |
| `docs/` | development notes |

## Language

Documentation and code are written in English; the Portuguese README is kept alongside it.
Some older code comments and the in-game launcher are still in Portuguese.

## License and credits

The readers of the other games in `converter/` were written from the MIT projects listed in `converter/CREDITS.txt`; they run in **quickjs-ng** (MIT) and use the zlib reader of **fflate** (MIT).

The "Bonus Try super help" mod (launcher, Settings > Mods) comes from **Vicen04/Dw1DataAndPatches**.
The icon is a crop of artwork made by the project author (installer/art/).

The 60 fps mode (20 Hz logic with interpolated frames), the gcc fixes and several bug fixes for
the original game come from **dw1horizon** by Felix Carmona (MIT license, © 2026 felixcarmona),
applied as patches on top of the decomp by `tools/prepare_base.sh`. Patches `0006`–`0008` in
`patches/` adapt that code to the port.

Digimon World is © Bandai. Sony headers and libraries are not part of this repository.
Use only with a copy of the game that you own.

## Translating the dialogues

A Brazilian Portuguese translation (dialogues and menus) is bundled in `translations/pt-BR/`; the Windows installer copies it to `Translation\` when you pick Português, and switches the game language to Portuguese. The bundled files contain only the translation, matched by page ID, with no original game text.

Some labels are pictures inside the game's textures (PROFILE, NAME, ITEM, ...). `Translation\labels*.txt` replaces them: the file holds only new palette indexes plus a checksum of the original pixels (the patch is applied only to the matching texture), never the original picture. `tools/make_labels.py` builds it from `translations/pt-BR/labels_source.json` and your own disc's extracted textures.

You can also write your own. The port shows any translation placed in the `Translation` folder, and nothing from the game is in this repository: the text file is generated from your disc. Your files override the bundled ones. `tools/strip_translation.py` turns a working file into a translation-only file for sharing.

1. Run `DigimonWorld.exe --export-texts` in the game folder. It writes `Translation\dialogues.txt`.
2. Write each translation under the `=` line of its block. Keep the `{TAGS}`, lines of at most 32 characters, and do not add lines. Empty translations keep the original text.
3. Save the file(s) as `Translation\dialogues*.txt` (several files are fine) and start the game. Problems are listed in `Translation\translation_log.txt`.

Accented letters (á é í ó ú à â ê ô ã õ ç and capitals) are drawn by the port. Check a file with `tools/validate_translation.py`.

Menus and descriptions (item and move descriptions, battle messages, save and status screens, ...) are exported to `Translation\menus.txt` by the same command and read from `Translation\menus*.txt`. Names of items, moves, Digimon and places are not included. Strings marked `fixed` are laid out in columns and must keep the same number of characters (shorter text is padded with spaces).
