# Recordings and test scenarios

`--record FILE` writes a text file with everything needed to repeat a session, and `--replay FILE`
repeats it. "Play while recording" in the launcher does the same with `Debug/controles.txt`
(plus `Debug/card1_start.mcd`, the memory card at the start, and `Debug/log.txt`).
The same format, written by hand, describes test scenarios. Old recordings (controls only) still work.

One item per line; `#` starts a comment. Frames are emulated vblanks (60 per second).

| Line | Meaning |
|---|---|
| `FRAME HEX` | buttons held from this frame on |
| `set NAME VALUE` | setting that changes what the game does; later command-line options win |
| `change FRAME NAME VALUE` | a setting changed in the middle of the game (same names as `set`, plus `resolution`) |
| `panel FRAME KIND GROUP ROW A B` | change made in the test panel (`a` adjust, `n` typed number, `c` list choice) |
| `do FRAME ACTION [A] [B]` | scenario action; runs from this frame on, in file order, as soon as the game can take it |
| `expect FRAME NAME=VALUE ...` | the game state must have these values at this frame (the names of a `state` line, and `discipline`, `happiness`, `animation` and `figure` of the partner: -1 = 3D, 0 and 1 = standing, 2 = attacking, 3 = hit; `voice` and `voice_daily`, the voices loaded for battle and for outside, told apart by their size in bytes, 0 = no sounds; `near`, 1 when the partner is less than 800 units away from the player; `still`, 1 when the partner did not move in the last tick; `smooth`, 1 when its body did not jump up or down in the last 45 frames; `in_margin`, how many characters of the map stand in the margins of the wide picture; `popped_in`, how many appeared already inside the picture, margins included, in the last 60 frames; `hidden`, how many the game does not draw although their body is in the picture; `dialogue`, 1 when a dialogue box is drawn; `blocked_items`, the items on the ground on a tile where nobody can walk; `drift`, how far a bone of the partner is from where it was one turn of the animation ago (4096 = a whole turn); `menu_shake`, how far a bone of the model of the status page is from where it was in the picture before (0 = it stands still); `chart_shake`, how many positions of something drawn before were found under the icons of the chart since it was opened (0 = they stand still); `rare`, how many of Mamemon, MetalMamemon and Piximon are in the map; `wrong_names`, how many of those three do not have the name of their species; `eyes` and `mouth`, which ones the partner shows, for the species in `FACES` of `care_anims.c`: 0 = open, 1 = stern, 2 = tired, 3 = closed, 4 = happy, and 0 = shut, 1 = half open, 2 = open (-1 = none of them, or it has only one); `texture`, a sum of its texture, which changes when anything is copied over it; and `scenery`, the 2D pictures of the map that became 3D models) |
| `within FROM TO NAME=VALUE ...` | the same, but true at some frame from FROM to TO is enough: for what depends on chance or on how long a battle takes |
| `black FRAME X Y W H` | this area of the picture must be black (320x240 pixels, or 426x240 in widescreen) |
| `lit FRAME X Y W H` | this area must not have black parts (at least 98% of it is lit) |
| `black` / `lit` `FRAME X Y W H LIMIT` | the same with another limit: a pixel is lit when its brightest channel is above LIMIT (0-255; 8 without it) |
| `end FRAME` | where the scenario ends (`--frames 0` runs up to here, or to the last checkpoint) |
| `state FRAME ...` | checkpoint of the game state (one a second), compared during the replay |

Settings: `smooth_60`, `widescreen`, `bonus_super`, `run`, `battle_speed`, `digimon_3d`, `rare_encounters`, `buy_amounts` (both off when the file does not mention them),
`original_text`, `no_sound`, `videos`, `expanded` (expanded evolutions; off when the file does not mention it). The resolution and other drawing-only settings are not saved.

Actions:

| Action | Effect |
|---|---|
| `teleport MAP ENTRANCE` | goes to a map |
| `talk N [1]` | talks to character N (0-7) of the map; a wild Digimon starts its battle. With 1, goes on if nobody is there |
| `bathroom` | the partner uses the bathroom of this map |
| `place_item ID TILE` | an item appears on the ground, on tile 100 * column + row |
| `roll N` | every number that the scripts draw is N (-1 = chance again) |
| `mash 0/1` | presses Cross again and again outside battles |
| `finish` | ends the run as soon as the player is free |
| `section N` | runs section N of the map's script |
| `tournament CUP [N]` | plays a whole tournament (in map 208, with Digimon recruited). N = 1: only new species among the opponents; N from 180 on: only that one |
| `rivals N` | in the bracket of a tournament, fails if fewer than N opponents are new species, or if an icon of theirs is damaged |
| `calendar` | with the calendar of the tournaments open: fails if a cup is not under its own day |
| `pstat N VALUE` | fails if value N of the scripts is another one |
| `has_item ID AMOUNT`, `has_merit POINTS` | fails if the player has another amount of this item, or of merit points |
| `cup CUP`, `no_cup CUP` | fails if the partner cannot (or can) enter this cup, 0 to 22 |
| `evolve DIGIMON` | evolves the partner (nothing happens if it already is this Digimon) |
| `become DIGIMON` | the partner becomes this Digimon at once, without the scene (it starts a new life) |
| `hungry ENERGY` | the partner asks for food now, with this energy (what the meals fill; from its limit on, a meal leaves it satisfied) |
| `partner_age HOURS` | hours since the last evolution, so that the next natural evolution comes by itself |
| `animation N [ANGLE]` | the partner stands where the player is and only plays animation N |
| `death`, `battle_death` | plays the death scene only (it does not take a life or run the story after it) |
| `only_move MOVE [1]` | all attacks of the partner's species (with 1: of the characters of the map) become this move |
| `weak` | the characters of the map have 1 HP (short battles) |
| `finishers [1]` | in a battle, fills the enemies' finisher bars (1 = the partner's) |
| `flatten N` | in a battle, fighter N (0 = the partner) becomes a 2D picture |
| `use_finisher` | in a battle, the partner uses its finisher |
| `playtime N` | frames of the played time (0-1199); the icons of the chart move with it |
| `check_half_turn` | checks that turns of exactly 180 degrees end |
| `flag N 0/1`, `item ID AMOUNT`, `money AMOUNT`, `merit POINTS` | changes values (`item` adds to what the player has; amount 0 = takes all of them) |

Example: teleport, start a battle and press Cross once.

```
set videos 0
do 850 teleport 20 0
do 1200 talk 0
1400 40
1406 0
```

The save must be loaded first, so a scenario also needs the controls that go through the title
screen (copy them from a recording) and a memory card. Any memory card must do: set in the scenario all it depends on
(flags of scenes already seen, every stat an evolution looks at) and use `within` in battles.

- The replay plays on a copy of the card (`FILE.card.mcd`). It uses `--card`, or the
  `card1_start.mcd` next to the file, or the normal card.
- At the first checkpoint that does not match, the log shows both states (`[replay] DIVERGED`).
  With `--frames N` the program ends with code 3 if the replay diverged or an action never ran.
- While recording or replaying, the game does not look at the computer's clock: a slow frame does not
  skip a game frame, so the result does not depend on the speed of the computer. On a computer that
  cannot keep up, the game runs slower instead.
- The translation files are not part of the recording. Use the same ones: text length can change
  how long a dialogue takes.
- `tests/run_scenarios.sh GAME DISC PRIVATE_FOLDER [NAME...]` (names: only those) runs every file of `tests/scenarios` and your own
  recordings, without a window. The memory cards stay in the private folder.
- Never commit memory cards or anything extracted from the game.
