# The recipe

## Files of a species

| File | What |
|---|---|
| `converter/species/<name>.js` | exports `build(discs, step)`, which returns `{ file name: bytes }` |
| `converter/species/<name>_assets.js` | only our work: `FIGURES`, `PALETTE`, `ICON`, `TEXT` (the `digimon.txt`) |
| `<name>_moves.js`, `<name>_attacks.js` | when many movements are written by hand (Tailmon) |
| `converter/main.js` | import and `RECIPES` |
| `converter/species.json` | number, name, recipe, `discs` besides World 1, files with the SHA-1 of the approved ones |
| `src/platform/finishers.c` | effect of the finisher |
| `tests/new_species/<name>_*.txt` | scenarios |

Result: `<NAME>.MMD`, `<NAME>.TIM`, `<NAME>_skeleton.bin`, `icon.tim`, `digimon.txt`, and if needed `<NAME>.VHB`, `<NAME>_daily.VHB`, `egg.tim`.
`python tools/species_sha1.py <number> <folder>` writes the SHA-1s of the files that the entry already lists, so add their names first. They are
inside the executable: build again after changing them. A species that changes its name keeps the old one in `was`.

Never in the repository: anything of the discs, not even a table of numbers copied from an original animation. Keep the origin and the adjustments.

## Which species to read first

| Case | Example |
|---|---|
| World 2 model | `tailmon.js` (with Rumble Arena), `garudamon.js` (with Card Battle) |
| Card Battle model | `salamon.js`, `atlurkabuterimon.js`, `veedramon.js` |
| Two legs, big hands, movements by hand | `tailmon.js` + `_moves` + `_attacks`, `lib/puppet.js` |
| Four legs | `salamon.js` |
| Wings / four arms and a shell | `garudamon.js` / `atlurkabuterimon.js` |
| Baby made from one of the disc, other shape or texture | `nyaromon.js`, `yukimibotamon.js`, `lib/mold.js`, `lib/soft.js` |
| Own egg | `yukimibotamon_egg.js`, keys `egg` and `birth` |

Readers: `dw1`, `ra`, `dcb`, `dw2` in `converter/lib/`. **A disc that has no reader yet (World 3) is a task of its own,** which also touches the
launcher: `git show --stat 36b47e8` has every place that World 2 needed. Tell the user that players will be asked for one more disc.

## Model and texture

- `reroot` / `reorder` (`lib/order.js`): every parent before its children. World 1 faces -z; turn the model if its disc looks the other way
  (`about` in `tailmon.js`).
- `convert` (`lib/own.js`) writes model, texture and own animations. Up to 64 bones, 512 KB, one texture of 256x128 with 16 palettes of
  16 colors; `spare` keeps room for the other eyes.
- Size: measure `height` against originals of that level, and say the proportion.
  The parent of comparison for a baby is the baby it was made from.
- `lib/joints.js` closes the seams of models made of closed pieces; `lib/eyes.js` and `lib/mouths.js` draw the versions of the face. Ask for or
  use the pictures of expressions that the user sends.

## Pixel art

`devTools/pixelArt` (almost 500 files of 32x32 in `app_0`, **without names**; other sizes and folders besides). Make a sheet with their numbers, choose by
looking, and tell the user which one was used, because it may be another Digimon.

- `ICON`: 16x16 in color, up to 15 colors and the transparent one. The second picture of its movement is made by the port.
- `FIGURES`: four of 32x32 (standing 1, standing 2, attacking, hit), only black and white. If the art has just one pose, make the others from it.
- `PALETTE`: copy the one of `salamon_assets.js`.
- `assets.py` in the scripts of `workshop.md` turns a PNG into these strings.

## digimon.txt

Every key is explained at the top of `src/platform/new_digimon.c`. What is easy to miss:

- `body` lends steps, sounds and missing animations; `care` lends the raising data; `voice` the voice. Three different choices.
- `map`: which bone of `body` moves each bone, from bone 1; -1 none, -2 its own standing animation. Its length is the number of bones less one,
  otherwise it is ignored.
- `moves`: at most 16, 200 = its own finisher, last. The first is animation 46. Choose techniques that this body can do. A save keeps the
  techniques by place in this list: after a release, do not remove or reorder them. Adding one moves the finisher, which comes last: warn the user.
- `finisher`, `finisher_effect`, `finisher_power` (so far 170 and 180 in Rookies, 340 in Ultimates; look at the ones of the same level), `finisher_reach` when it touches.
- **`training` and `bubble` are needed in every species that fights;** without them it trains with the attack of the lender and the balloons are off its head.
- `mouth`, `hit`: where the techniques leave from. `loose`: tail and ears that go from one pose to another little by little. `glide`: animations of one that flies, which the whole body enters and leaves little by little.
- Babies: no `moves` and no finisher, they use the technique of `body`.

## Evolutions

- Both sides: `from` / `to` here, and `to` in the `_assets.js` of the species before it (its SHA-1 changes too). When it takes the place of
  one that became a Mega, take the links of that one and add `to` the Mega.
- `req`: from, HP, MP, offense, defense, speed, brains, mistakes, weight, discipline, happiness, battles, techniques, flags. **HP and MP are
  divided by 10.** Compare with originals of the level.
- Among the ones whose requirements are met, the best average of the stats that each one asks for wins. So it must be reachable next to its
  brothers: Tailmon lost to Unimon (HP), Angemon (MP and brains) and Garurumon (MP and speed) until the scenario raised what only she asks for.
- One more species may add a column to the chart and move the others: run `chart_icon_moves` and look at the chart.
- Links chosen by you are provisional: say so, and note them in the plan.
