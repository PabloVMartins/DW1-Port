---
name: digimon-animations
description: Adjusts, creates or reviews the animations, techniques (skills) and finishers of the new Digimon of DW1-Port (converter/species, src/platform/finishers.c). Use it whenever the user reports or asks for anything about how a Digimon moves, attacks or sounds - "ajustar animação", "golpe", "skill", "finish", "mão entrando no corpo", "pulso desencaixado", "flutuando", "deslizando", "escorrega no chão", "teleporta", "braço dentro da perna", "efeito sai na hora errada", "boca não abre", "olhos", "voz" - and when adding a species, before showing its movements for the first time.
---

For a species that does not exist yet, `new-digimon` has the whole route and calls this skill for the movements.

# Animations and techniques of the new Digimon

What the user corrected in Veemon, Veedramon, AeroVeedramon, Chicomon, Chibimon, Garudamon, AtlurKabuterimon, YukimiBotamon,
Nyaromon, Salamon and Tailmon. Most requests repeat a fault that was already solved in another species: look for it here first.

- [references/animations.md](references/animations.md): numbers of the animations, fault -> cause -> tool, what the user expects of each movement.
- [references/techniques.md](references/techniques.md): timing of the effects, reach, finishers, voices, DigiExtrator.

Paths are from the root of the repository. `CLAUDE.md` rules on branches, tests and clean-up apply.

## Steps

1. **Name the animations.** The user uses the names of DigiExtrator ("Segundo parado" = 1). Turn each item of the request into a
   number with the table in `animations.md`. The user may mean a battle technique by its name or its place in the bar: `moves` in the
   `digimon.txt` (inside `<name>_assets.js`) gives technique -> animation, the first one 46. If two movements fit, ask which.
2. **See the fault before touching anything.** Replay the recording when there is one (`game/Debug/controles.txt`, `log.txt`,
   `card1_start.mcd`; `docs/RECORDINGS.md`) and check that it was made with the current build. Measure:
   `python .claude/skills/digimon-animations/scripts/measure.py "game/New Digimon/<n>_<Name>"` (`--help` for the rest).
   Look at it in DigiExtrator from at least two angles, front and side: hands inside the body only show in one of them. A fault that
   does not show there (falling behind, a jump between animations) has to be seen in the game.
3. **Find the cause, not the frame.** The same fault in many animations has one cause (the bone map, the size of the step, a wrist
   that follows the lender). Fix it in the function that brings all of them, then only the exceptions one by one.
4. **Change the recipe**, `converter/species/<name>.js`. General code goes in `converter/lib/`, and then the other species must come
   out identical (their SHA-1 in `converter/species.json`). Never edit the built `.MMD` as the solution.
5. **Check every item of the list**, and the rest of the animations too, in this order. Go back to step 4 at the first fault.
   1. **Measure:** `measure.py <new> --against <old>`: only the animations that had to change did, and the numbers got better.
   2. **DigiExtrator** (`devTools/Editores 3D/DigiExtrator.html`, with the folder of the build under test), the main place to look at
      movements. Reload it and open the folder again after each build.
      - "Modelos e animações": each changed animation, whole, from the front, the side and behind: hands, wrists, joints, feet, eyes,
        mouth, first and last frames, loop.
      - "Testar golpe": each changed technique, near, at middle distance and far, against a big and a small target: the frame and the
        place the effect leaves from, the reach, the hit.
      - A finisher whose effect is new or changed: page updated and the finisher seen playing and hitting there (step 7 of "Own
        finisher" in `techniques.md`). Without it the task is not finished.
      - When the page cannot be used, pictures of the frames from the same angles; say so in the report.
   3. **The game**, which has the last word: the page has a copy of parts of the port and may be out of date. If they differ, find out
      why. Look here at what the page does not show: following the player, the change from one animation to another, training,
      evolution, the voices that are loaded, a whole battle.
   4. **Scenarios** of that species in both builds (`DW_BASE=0x1400000`). A movement fault that can be measured in the game gets a
      scenario that fails without the fix (`near`, `still`: see `tests/new_species/salamon_follows.txt`).
6. **Install and report.** Update the SHA-1s, build, put the executable and the species in `game/` when the user is going to test.
   Answer item by item, in the user's order and with the user's names; say what was only seen in pictures, what was not heard, and
   where a contact remains. Never say "fixed" for something not looked at.

Wait for approval before committing. "De resto está ok" means: do not touch the rest. If the same fault exists in a movement that was
not mentioned, say so and offer it, as with the hop of Horn Buster after the one of Buster Dive.

## What the user wants

- **Natural for that Digimon.** A borrowed movement is a start, not the result. A cat runs on four legs and turns around before lying
  down; a bird guards with her wings; four arms guard with four arms. Look up how the character behaves when needed.
- **Movements from its own games first**, when the disc has one (World 2, Rumble Arena, Card Battle), then the lender of World 1, then
  one written by hand. Follow the origin the user names for each one.
- **Contact that makes sense.** Feet stay where they land, hands push or hold what they touch, nothing goes through the body.
- **Each Digimon has its own finisher**, effect included. Reusing the shape of another in new colors was refused: the V of
  AeroVeedramon was recognized in Garudamon. A borrowed effect is only a placeholder, and must be announced as one.
- **The original model is right.** Repair seams without changing proportions: the thicker neck of Salamon was refused.
- **Compare with the originals of the disc** for size, step, reach and icon, with numbers.
- **2D pictures of battle in black and white**; colors only in the icon.
- Sound cannot be heard from here: say which bank is loaded and let the user judge.
