// Angewomon: model, flight, two attacks, fall and victory from Digital Card Battle; the other attacks are of Angemon, whose
// body has the same joints, and so does she in World 2, where some of the poses come from. The everyday movements are made by hand (angewomon_moves.js). She does not walk: whenever she goes from one
// place to another she flies, as at the end of her victory.
import { convert } from "../lib/own.js";
import { reorder } from "../lib/order.js";
import * as A from "../lib/anim.js";
import { cut, fitter } from "../lib/borrow.js";
import { picture, bytes } from "../lib/soft.js";
import { actor, moves } from "./angewomon_moves.js";
import { FIGURES, PALETTE, ICON, TEXT } from "./angewomon_assets.js";

// bones: 1 hips, 2 chest, 3-5 head, 6-8 and 9-12 arms, 13-16 and 17-20 wings, 21-22 and 23-24 ribbons, 25-27 and 28-30 legs
const ORDER = [22, 0, 1, 2, 3, 4, 5, 29, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 23, 24, 25, 26, 27, 28];
const MAP = TEXT.match(/^map = (.*)$/m)[1].trim().split(/\s+/).map(Number);       // of Angemon
const ANGEMON = 20, SCALE = 0.9, SIZE = 1.0;       // SIZE: compared to Angemon
const HEAD = [3, 4, 5], ARMS = [[6, 7, 9], [10, 11, 12]], LEGS = [[25, 26, 27], [28, 29, 30]], LOOSE = [13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24];
const { ground, join } = fitter({ map: MAP, size: SIZE, tail: LOOSE, head: HEAD, arms: ARMS, legs: LEGS, hisLoose: [10, 11, 12, 13, 14, 15, 16, 17, 25] });
const AIR = 84;                                 // frame of the victory, up in the air, with the body straight: the pose that everything starts from
const HERS = [42, 43, 47, 53];                  // victory, fall and two attacks, from her disc
const SHOT = 40;                                // frame of the finisher on which the arrow of light leaves (finishers.c)

const clip = (m, id) => m.clips.findIndex((c) => c.id === id);
const whole = (m, id, N, a = 0, b = m.clips[clip(m, id)].n - 1) => cut(m, clip(m, id), N, [[1, a], [N, b]]);

export async function shape({ dcb, dw1, dw2 }) {
  const m = reorder(await dcb.list.find((x) => x.num === 170).load(), ORDER);
  const r = convert(m, {
    0: { frames: whole(m, 0, 43), loop: [1, 43] },
    2: { frames: whole(m, 6, 2, AIR, AIR) },
    42: { frames: whole(m, 6, 62, 0, 82) }, 43: { frames: whole(m, 5, 60, 0, 90) },
    // her own attacks do not go to the enemy: they are for techniques that are shot, with the blow on the frame of the effect
    47: { frames: cut(m, clip(m, 1), 32, [[1, 0], [15, 24], [32, 34]]), sounds: [[4, 0x436], [15, 0x437]] },
    53: { frames: cut(m, clip(m, 2), 44, [[1, 0], [16, 28], [26, 46], [44, 66]]), sounds: [[4, 0x436], [26, 0x437]] }
  }, { scale: SCALE, moves: 11 });
  const [gm, gs] = await dw1.list.find((x) => x.num === ANGEMON).raw(), G = A.load(gm, gs), M = A.load(r.mmd, r.sk), out = {};
  M.legs = LEGS;
  const own = M.clips, guard = { r: own[0].r[1], l: own[0].l[1] };
  // the attacks of Angemon
  for (const q in G.clips) if (q > 46 && q < 56) out[q] = ground(M, A.transfer(M, G, MAP, G.clips[q], SIZE), G, G.clips[q], ARMS.flat());
  const P = actor(M, { r: own[2].r[1], l: own[2].l[1] }, guard);
  G.y28 = G.clips[28].r.map((_, f) => f ? A.world(G, G.clips[28].r[f], G.clips[28].l[f])[1].t[1] : 0);
  const sleep = ground(M, A.transfer(M, G, MAP, G.clips[9], SIZE), G, G.clips[9], ARMS.flat());
  Object.assign(out, moves(P, G, await dw2.list.find((x) => x.num === 234).load(), sleep, SHOT));
  out[56].sounds = [{ f: 4, s: 0x436 }, { f: SHOT - 1, s: 0x437 }];
  const lying = out[43], ready = { r: out[33].r[1], l: out[33].l[1] };
  for (const q of HERS) out[q] = { ...own[q], bytes: undefined, sounds: own[q].sounds.length ? own[q].sounds : G.clips[q].sounds };
  // the knees apart, and from the pose of battle to it again; from the air (42, 53) she takes longer to come down
  for (const q in out) if (q >= 42 && q !== "44" && q !== "46" && q !== "56") out[q] = join(M, P.knees(HERS.includes(+q) ? out[q] : P.dress(out[q]), q === "42" ? 10 : 4, q === "47" ? 12 : 0), ready, 3, q === "43" ? 0 : q === "42" || q === "53" ? 14 : 6, false);
  // the fall ends as the movement of getting up begins, still and with the back on the ground
  out[43] = P.fuse(out[43], lying, 13, 19);
  // the second technique, with the feet on the ground
  out[47] = P.rise(P.plant(out[47], ready));
  for (const q of [0, 1, 2, 3, 4, 11, 27, 28, 35, 36, 42]) out[q].sounds = beats(M, out[q]);
  return { M, G, r, out };
}
// The sound of the wings, the one that Piximon makes in each beat: when they are farthest behind and start to come forward
const FLAP = 0x10f, WING = 13, LEAST = 20;
function beats(M, c) {
  const tip = M.V[WING].reduce((a, p) => Math.hypot(...p) > Math.hypot(...a) ? p : a), back = [0], own = c.sounds.filter((x) => x.s !== FLAP);
  for (let f = 1; f <= c.N; f++) {
    const w = A.world(M, c.r[f], c.l[f]), v = A.ap(A.tr(w[2].M), A.ap(w[WING].M, tip));
    back[f] = Math.round(Math.atan2(v[2], Math.abs(v[0])) * 180 / Math.PI);
  }
  for (let f = 2, top = 1, low = 0; f <= c.N; f++) {       // `low` is 0 while they go back; a beat is at least LEAST degrees
    if (!low && back[f] > back[top]) top = f;
    else if (!low && back[top] - back[f] >= LEAST) { if (top > 1) own.push({ f: top, s: FLAP }); low = f; }
    else if (low && back[f] < back[low]) low = f;
    else if (low && back[f] - back[low] >= LEAST) { top = f; low = 0; }
  }
  return own.sort((a, b) => a.f - b.f);
}

// discs: { dw1, dcb, dw2: {disc, list} }. Returns { file name: bytes }. The voice is the one of Angemon (`body`).
export async function build(discs, step) {
  const { M, r, out } = await shape(discs);
  step(0.7);
  return { "ANGEWOMON.MMD": A.save(M, out), "ANGEWOMON.TIM": picture(r.tim, bytes(FIGURES), bytes(PALETTE)), "ANGEWOMON_skeleton.bin": r.sk, "icon.tim": bytes(ICON), "digimon.txt": Uint8Array.from(TEXT, (c) => c.charCodeAt(0)) };
}
