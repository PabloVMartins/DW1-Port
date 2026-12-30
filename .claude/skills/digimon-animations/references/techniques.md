# Techniques, finishers and voices

## When the effect leaves

The effect of a technique has a clock of its own, on the disc, and does not look at the animation. So the animation is made to fit it:

- `RELEASE` in `garudamon.js` and `atlurkabuterimon.js` has the frame of each technique, read from the scripts of the disc. Read the
  one of the technique in hand; it depends on the technique, not on the species.
- On that frame the arm is stretched, the wings are open or the head is already down. With the sound `0x437` one frame earlier, and the
  cry of the preparation, `0x436`, in frames 2 to 6.
- Shape: gather strength (still, no hop), strike in a few frames, hold the pose while the effect goes out, return to the guard with `join`.
- The place it leaves from: `mouth` (all) and `hit` (one technique) in `digimon.txt`. When it comes out too high, look first at the
  time: the fire of Spit Fire came out while the head was still going down.
- The offense training uses `training = animation frame`: correct it when the blow changes. `bubble` is needed as well.

- Not every technique suits every body: a kick was removed from Tailmon because she does not look like one who kicks. Choose the list by the character.
- Read the names: War Cry is a shout, not a spin. A technique without a movement of its own disc is written with `lib/puppet.js`
  (`tailmon_attacks.js`, table `HIT`).
- Removing a technique moves the following ones, and saves keep them by place. Before a release, only warn; after it, do not.

## Reach

- A technique that charges carries the body to the enemy. Compare the way ahead with originals that use it: Buster Dive goes 525 to
  1000 (HerculesKabuterimon 820) and hits up to 1050-1300. With 150 it missed as soon as the enemy moved back.
- The body leaves the crouch straight into the leap, with what hits pointing at the enemy, hits in the air and ends over there. Not:
  crouch, stand up, slide.
- Look at a small enemy too: the horn may pass over it.

Requests that show the standard: a punch is a straight arm, not a raised claw (Megaton Punch); a beam comes out of the mouth with the
head towards the enemy (Prominence Beam). Techniques brought from a lender with other proportions are the first to look at.

## Own finisher

`src/platform/finishers.c`; read its first comment and an effect that works, such as `draw_shadow_wing`.

1. A `draw_<name>(t, after)`: `t` is the frame of the attacker's animation, `after` the ticks since the hit (-1 before). Triangles with
   added light; `shade` takes light away.
2. A line in `EFFECTS`: frame of the hit, bone, touch or not, frame of the leap or of the shot, sounds. The animation of the recipe has the
   same two frames, and the bones are the ones of this model (the light of Garudamon once came out of her legs).
3. `finisher`, `finisher_effect`, `finisher_power`, `finisher_reach` in `digimon.txt`, and 200 in `moves`.
4. A theme from its name and its nature, in three moments: gathering, the way to the enemy, the hit. Shadow Wing: a pool of shadow,
   wings on fire, a bird of shadow and fire, dark feathers. No shape that belongs to another Digimon.
5. A scenario as `tests/new_species/salamon_puppy_howling.txt` (it starts after the first attack of the enemy). To see it in the
   game: test panel, "Finisher always ready".
6. The effect moves with the 60 fps passes: draw in render, from `t`, never count in it.
7. **Always update DigiExtrator**, for a new effect and for any change to one: run `compilar.sh` and `montar.mjs` (without Node, `page.py`: `workshop.md` of the skill `new-digimon`) as in
   `devTools/Editores 3D/modulo_golpes/LEIAME.md`, then open the page, tab "Testar golpe", and see that the finisher plays and hits.
   The finisher is not ready before that.

Babies have one technique, the one of `body` (113 to 120): no `moves` and no finisher.

## Voices

- `voice` = species that lends it, in battle and outside. Steps stay the ones of the movement.
- Koromon and the others with set 0 of `VLALL.VHB` are silent outside battles by `voice` alone: they need `<NAME>_daily.VHB`
  (`voice()` in `lib/soft.js`).
- The animations bring the sound numbers of their lender. With another voice, take the cries (3xx) of the animations of the voice's
  owner, at the same moments, and keep the steps (1xx): end of `shape` in `salamon.js`.
- Check with `voice` and `voice_daily` in a scenario. An empty bank has the same size as a good one: the check must fail with the old build.
- Rookies share the daily voices: Betamon, Agumon, Patamon and Biyomon sound the same outside battles, so changing among them only changes the battle.
- The voice of its own from Rumble Arena was refused twice (Veemon, Tailmon): the user prefers one of World 1.
- When none fits, a page with several candidates to listen to decides faster than guessing.

## DigiExtrator (`devTools`, outside git)

It carries a copy of the finishers and of the keys of `digimon.txt`. After a new or changed effect,
step 7 of "Own finisher"; after a new key, teach it to the page. A changed model only needs F5 and the folder
again. The user tests there, so an old page looks like a fault of the game.
