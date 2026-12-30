# Animations

20 frames per second. The game faces -z, y grows downwards. A partner has to have every number marked with *.

| N | DigiExtrator | Notes |
|---|---|---|
| 0* | Parado | loop |
| 1* | Segundo parado | loop; ill, sleepy or tired; also in the evolution. Usually the same movement as 14-18 and 34 |
| 2* 3* 4* | Andar, Andar cansado, Correr | loops that move forward; 35* and 36* are the ones of battle |
| 5* 7* | Parado feliz, Parado descontente | once |
| 8* 9* 10* | Comer, Dormir, Fazer cocô | once |
| 11* 12* 13* | Comemorar, Reação (susto), Recusar | 11 is also the reaction to being petted |
| 14* 15* 16* | Ferido ou doente, Com fome, Precisando ir ao banheiro | loops |
| 17* 18* 19* | Com sono, Cansado, Infeliz | loops; 18 ends every training |
| 21 24 28 | (sem nome: levantar), Olhar para cima, Descer de um lugar alto | 21, 24: only as a character of a map; 28: optional |
| 22* 23* 25* 27* | Dizer que sim, Olhar em volta, Olhar para baixo, Empurrar | 25: scolded; 27: loop, HP training |
| 33* 34* 37* | Guarda de batalha, Atordoado, Defender | 34 is really the weak guard (poison, HP up to 20%) |
| 40* 41* 42* 43* 44* | Golpe pela frente, pelas costas, Vitória, Desmaiar, Levantar | 44 starts where 43 ends |
| 46... | Técnica 1, 2... | one for each entry of `moves`; the finisher comes after the last. 46 is usually the offense training |

An animation missing in the `.MMD` is made by the game from `body` (`src/platform/care_anims.c`), without any of the corrections below.

## Fault -> cause -> tool

`fitter` is in `converter/lib/borrow.js`, and gives `ground`, `clear`, `hands`, `hips`, `plant`, `belt`, `pin`, `apart`, `inLegs`,
`inShell`, `unbend`, `hang`, `guardWith`, `join`, `direct`, `stride`. Read the comment of each one before using it.

| The user says | Cause | What solved it |
|---|---|---|
| mão "desencaixada" do pulso | the hand copies the turn of the lender's hand, whose wrist is another | the hand keeps in line with the forearm, in all the animations at once: `loosen` and `wave` in `lib/puppet.js`; `measure.py --bend <hands>` |
| mão ou braço dentro do corpo, da perna, do casco | other proportions than the lender | `apart` with `inLegs` / `inShell`, `hang` for arms at rest, arms more open in 1, 14-19; `arms` in `lib/fix.js` |
| cintura solta do quadril | the chest turns around a point far from the waist | `belt` + `pin` |
| asa partida ao meio | the outer half turns across the edge | a hinge: only the turn around the edge (`hinges`, `garudamon.js`) |
| pés saem do chão, "flutua" ao deitar ou dormir | the height comes from a tail, a hand or a horn that touches first | `ground` with the right `tail`, `head`, `hisLoose`; `hips` + `plant`; see `out[9]` in `atlurkabuterimon.js`. Measure the body: `--bones` |
| fica quicando ao sentar | the height is corrected frame by frame and follows what moves | one height for the whole stretch on the ground, written as a pose: `out[15]` in `tailmon_moves.js` |
| o corpo flutua ou sobe (recusar, andar, com sono) | arms longer than the legs: the height came from the gloves | the height comes from the feet and the body only: `settle` in `tailmon.js` |
| apoia ou empurra com a ponta da garra | the tip is the lowest point | the palm flat: channels `Ls Rs` of `puppet`, `Le Re` -90 against a wall |
| defende atrasado | the arms go up after the blow | the whole guard in frame 1 |
| desliza no chão ao andar ou correr | the body advances evenly, or the step was made as small as the body | same distance as the lender, body still while the feet are down: `stride` in `salamon.js`, `stay` in `tailmon.js` |
| se aproxima rápido demais, "teleporta" | the step is too short, it is left behind off the screen and the game puts it back | same as above. An even advance only trades this for sliding |
| anda em passos em vez de pular (bebês) | the movement of the wrong lender | hops and sounds of the baby it comes from; the way ahead is not scaled down |
| escorrega depois de cair | it goes on moving when it already lies | it stops when it lies still: `thrown` in `atlurkabuterimon.js`, `out[40]` in `garudamon.js` |
| não cai de verdade | the hit has no fall | a sequence of hit, thrown, on the ground, getting up (`poses`), from its own game |
| pulinho antes de agachar | it is in the original movement | `direct` between the guard and the crouch |
| salto brusco no fim ou no começo | poses that do not meet | `join` with the guard; 44 joined with the end of 43 |
| chifre, orelha, cauda sobem a cada passo | loose parts copy a bone that is not theirs | `swing` in `lib/soft.js`; `loose` in `digimon.txt` blends them between animations |
| cauda sem vida | it is still | late compared with the body: back when running, down when it goes up, behind in a somersault, never through the ground |
| textura vazando no pescoço ou nas costas | the bend uncovers the inside | less bend of the head, or the piece follows half of it (`collar`, `salamon.js`) |
| riscos claros nas juntas | closed pieces drawn from far to near | `lib/joints.js`, without making any piece thicker |
| sem expressão nos olhos | one eye only | `lib/eyes.js`: drooping when tired or ill, closed when asleep or fallen |
| não abre a boca para comer | one mouth only | `lib/mouths.js`: wide to bite, small to chew, sad in 7, 13, 19, scream in 12, 40, attacks |

## What each movement must show

Approved in Tailmon: `converter/species/tailmon_moves.js` has one of each, written by hand with `lib/puppet.js`. For a body with two arms and two legs, start there.

- **Walk, run:** as the animal. Feet lock flat where they land; tired, it still lifts them. Its step covers what the lender's does.
- **Eat:** takes the food in one hand, takes it to the mouth, opens it, chews, more bites, ends happy. The other arm hangs down. The food itself is not
  shown: no Digimon of the game does it, and the user wants it as in the others.
- **Sleep:** goes down with the feet on the ground, then the body lies on it. A cat goes down while it turns around, palms on the ground and
  tail low, then lies curled.
- **Hungry, seated:** once seated, only the breath moves.
- **Needs the toilet:** the hands in front of the bottom, without going in.
- **Displeased, unhappy, refusing:** a gesture of its character, arms away from the body.
- **Push:** arms almost straight from the shoulder ahead, palms on the rock and not the claws, feet pushing.
- **Defend:** hands or claws in front of the face, almost crossed; every arm it has; already there in frame 1, since the game starts it at the blow (all the originals do), then holds.
- **Hit:** falls on its back from the front, on its front from behind; then gets up. Defeat and 44 on the same side.

## Checks that found faults others missed

- Numbers to compare, sliding in one cycle of 2 / 4 / 3 (measure of the time): Salamon 9 / 17 / 37, Patamon 18 / 6 / 321.
- `gap` of `measure.py` above some units in an everyday movement: a joint that opens. High values are expected where the chest is
  pinned to a waist (AtlurKabuterimon, bone 2) and in the last bone of a stretched tail.
- A changed texture (`tex`) must be written after the instruction of the frame, or the game takes it as the start of a loop.
- The game plays 2 and 4 outside, 35 and 36 in battle: correct both pairs. Many numbers are the same movement: correct all of them.
- A model has up to 512 KB.
