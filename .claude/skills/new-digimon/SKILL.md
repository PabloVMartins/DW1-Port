---
name: new-digimon
description: Adds a new Digimon species to DW1-Port from start to finish - model from the player's discs or made by us, pixel art, digimon.txt, evolutions, techniques, own finisher, voice, tests, installation and delivery. Use it whenever the user asks for a Digimon that the port does not have yet - "adicionar", "implementar", "criar" or "quero o <Digimon>", "nova espécie", "novo Digimon", "vem do World 2 / Rumble Arena / Card Battle", "no lugar do <Digimon> que virou Mega", "evolução da <Digimon>" - or asks what is missing to finish one. For the movements, attacks and sounds of a species that already exists, use digimon-animations instead.
---

# A new Digimon, from the request to the merge

The route that Garudamon, AtlurKabuterimon, YukimiBotamon, Nyaromon, Salamon and Tailmon took, with what the user had to send back in each
one. The aim is that the first version already comes without those faults.

- [references/recipe.md](references/recipe.md): files, `digimon.txt`, model, texture, pixel art, evolutions.
- [references/workshop.md](references/workshop.md): how to build, look and test on this computer.
- Skill `digimon-animations`: everything that moves, hits or sounds. **Load it before step 4.**

Paths are from the root of the repository; `CLAUDE.md` applies. `devTools/PLANO_Novos_Digimon.md` (outside git) has the user's decisions and
the table of species: read sections 1 to 3 before starting.

## Steps

1. **Gather what the user decided.** Usually: name, disc of origin, place in the evolution, animations to reuse, where the pixel art is,
   "com finish próprio". Use the name they give, even if the disc has another (Gatomon is Tailmon, MegaKabuterimon is AtlurKabuterimon).
   Look for the rest yourself; only ask what nothing can answer. What you choose for them (evolutions, requirements, techniques, voice,
   picture without a name) goes on a list for the report.
2. **Look at the material before writing anything.** The model and all its animations in each disc that has it, drawn side by side with the
   numbers of the bones; the pixel art in a sheet; the species that lends the rest. Take the next free number from
   `converter/species.json` (180 to 211) and create `feat/<name>` from an updated `main`.
   If another session is using this checkout, work in a worktree of its own.
3. **Body:** recipe, texture, size compared with originals of the same level, pictures and icon, `digimon.txt`, registration
   (`recipe.md`). Look at it **in the game** early: it draws triangles from far to near without a depth test, so a model that is perfect in a
   preview can show its seams there (neck, legs and ears of Salamon).
4. **Movements, techniques, finisher and voice,** with `digimon-animations`. All the numbers marked * have to be there and be looked at, not
   only the ones that came from its own disc. The order that wastes the least:
   everyday movements -> eyes and mouth -> battle -> each technique on the frame of its effect -> finisher -> voice.
   A finisher of its own always ends with **DigiExtrator updated** (step 7 of "Own finisher" in `techniques.md`).
5. **Check yourself against the list below,** then the scenarios (`workshop.md`), in both builds.
6. **Install in `game/` and report.** The user tests there and in DigiExtrator. Say where each part came from, what you chose for them,
   what is still provisional, what was only seen in pictures, and that sound was not heard. Leave it uncommitted.
7. **Rounds of corrections.** They come as a list by movement: `digimon-animations`, item by item. What was approved is not touched again.
8. **Deliver only when the user says so.** "Abra PR e faça merge" covers the commit, the PR and the merge, not a release: that is a separate
   request, with `DW_VERSION`. Before the merge: bring in `main`, run all the scenarios again. After it: branch deleted, `game/` with the final build,
   test material cleaned (`CLAUDE.md`), table of the plan updated.

## What was sent back in the last ones: check before showing

| Part | Look for |
|---|---|
| Pictures of battle | **black and white only**; colors only in the icon |
| Icon | body in the middle of its box, not counting the tail; the size of its neighbors; outline in the color of the disc's |
| Texture | seams at neck, legs, ears, waist and wings, in the game; no part thicker than in the original; colors as in the reference pictures |
| Face | eyes droop, close and get stern; the mouth opens to eat, shout and attack |
| Hands | in line with the forearm, outside the body and the legs, in every borrowed movement |
| Ground | nothing floats, bounces or slides; it keeps up with the player walking and running |
| Defense | the whole guard already in frame 1 |
| Techniques | the right body for each one: no kick for who does not kick, a shout for a shout; it hits when the effect leaves; it reaches the enemy |
| Finisher | own shape, seen in DigiExtrator and in a battle |
| Babies | the technique of babies is there; the egg has no cut corners; the size is the one of the baby it comes from |
| Voice | fits the animal (a cat does not chirp), loaded in battle **and** outside |
| Neighbors | the species before evolves into it; the others come out identical |

"Natural for that Digimon" wins over "came from the disc": when a borrowed movement does not suit the body, write one
(`converter/lib/puppet.js`), as was done with most of Tailmon's. Doing so at once saves a round.
