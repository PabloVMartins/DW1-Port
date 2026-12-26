// AeroVeedramon: model and three special attacks from Digital Card Battle. The rest are the animations of MetalGreymon,
// who also stands on two legs with wings and a tail.
import { convert } from "../lib/own.js";
import * as A from "../lib/anim.js";
import { feet } from "../lib/fix.js";
import { cut, steps, fitter } from "../lib/borrow.js";
import { FIGURES, PALETTE, ICON, TEXT } from "./aeroveedramon_assets.js";

// bones: 1 hips, 2 chest, 3 neck, 4 head, 5 jaw, 6-8 and 9-11 arms, 12-14 and 15-17 legs, 18-20 tail, 21-22 and 23-24 wings
const MAP = [18, 2, 3, 4, 5, 11, 12, 13, 7, 8, 9, 27, 28, 29, 23, 24, 25, 19, 20, 21, 17, 17, 15, 15];
const SCALE = 1.06, SIZE = 1;
const TAIL_BONES = [18, 19, 20], HEAD_BONES = [4, 5], ARM_BONES = [[6, 7, 8], [9, 10, 11]], LEG_BONES = [[12, 13, 14], [15, 16, 17]];
const { stride, ground, clear, waist, hands, hips, join } = fitter({ map: MAP, size: SIZE, tail: TAIL_BONES, head: HEAD_BONES, arms: ARM_BONES, legs: LEG_BONES, hisLoose: [4, 5, 19, 20, 21] });
const WALK = [2, 3, 4, 27, 35, 36], STAND = [1, 14, 15, 16, 17, 18, 19, 34], SICK = [1, 14, 18, 34];
// attacks that come from MetalGreymon: [number here, number in MetalGreymon]
const FROM_METALGREYMON = [[48, 50], [49, 46], [50, 48], [51, 55], [52, 54], [53, 56], [54, 53], [55, 59]];

// The model comes with its arms down to the ground and its wings open to the sides. Standing pose, as in MetalGreymon:
// elbows bent, wings raised. [bone of the model]: turns in degrees around x, y and z
const POSE = { 5: [15, 0, 12], 6: [-60, 0, 0], 8: [15, 0, -12], 9: [-60, 0, 0], 20: [-25, 0, 35], 22: [-25, 0, -35], 17: [6, 0, 0] };
const turn = ([x, y, z]) => A.quat([x, y, z].map((v) => v * 2048 / 180));

async function shape({ dcb, dw1 }) {
  const m = await dcb.list.find((x) => x.num === 136).load();
  const rest = m.rest.map((t, b) => [b ? t.slice() : [0, t[1], 0], POSE[b] ? turn(POSE[b]) : [0, 0, 0, 1]]);
  // the take-off goes too high for the camera of the battles
  const fly = cut(m, 1, 62, [[1, 0], [6, 5], [14, 22], [22, 43], [34, 86], [39, 100], [44, 108], [50, 114], [62, 114]]);
  for (const f of fly) f[0][0][1] = rest[0][0][1] + (f[0][0][1] - rest[0][0][1]) * 0.2;
  const r = convert(m, {
    0: { frames: [rest, rest] },
    46: { frames: cut(m, 2, 22, [[1, 31], [6, 44], [9, 52], [12, 62], [22, 76]]), sounds: [[9, 0x437]], move: steps(22, [[1, 0], [6, 0], [9, -90], [12, -90], [20, 0], [22, 0]]) },
    47: { frames: cut(m, 3, 32, [[1, 0], [8, 18], [18, 55], [23, 75], [27, 90], [32, 96]]), sounds: [[4, 0x436], [24, 0x437]] },
    56: { frames: fly, sounds: [[4, 0x436], [37, 0x437]] }
  }, { scale: SCALE, moves: 11 });
  const [gm, gs] = await dw1.list.find((x) => x.num === 12).raw(), G = A.load(gm, gs), M = A.load(r.mmd, r.sk), out = {};
  M.legs = LEG_BONES;
  const bring = (c, skip = []) => clear(M, clear(M, ground(M, waist(M, A.transfer(M, G, MAP, c, SIZE)), G, c, skip), 18, TAIL_BONES, 1.4), 4, HEAD_BONES, 1.2);
  for (const k in G.clips) if (k < 46) out[k] = bring(G.clips[k]);
  for (const [to, from] of FROM_METALGREYMON) out[to] = bring(G.clips[from]);
  for (const k of WALK) out[k] = clear(M, hands(M, stride(M, out[k], out[0], G, G.clips[k], G.clips[0])), 18, TAIL_BONES, 1.4);
  for (const k of STAND) out[k] = clear(M, hands(M, hips(M, feet(M, bring(G.clips[k], ARM_BONES.flat()), { rest: out[0] }), out[0], G, G.clips[k], G.clips[0], SICK.includes(k) ? 0.5 : 1)), 18, TAIL_BONES, 1.4, -14);
  for (const c of Object.values(out)) for (const p of c.loops) if (p.e <= c.N) for (let b = 1; b < M.n; b++) { c.r[p.e][b] = c.r[p.s][b].slice(); c.l[p.e][b] = c.l[p.s][b].slice(); }
  const guard = { r: out[33].r[1], l: out[33].l[1] };
  out[46] = join(M, waist(M, M.clips[46]), guard, 4, 7, true);
  out[47] = join(M, waist(M, M.clips[47]), guard, 5, 6, true);
  out[56] = join(M, waist(M, M.clips[56]), guard, 5, 11, false);
  return { M, G, r, out };
}

// discs: { dw1: {disc, list}, dcb: {list} }. Returns { file name: bytes }. The voice is the one of MetalGreymon (`body`).
export async function build({ dcb, dw1 }, step) {
  const { M, r, out } = await shape({ dcb, dw1 }), T = r.tim;
  step(0.7);
  const hex = (h) => Uint8Array.from(h.match(/../g), (x) => parseInt(x, 16)), px = hex(FIGURES);
  for (let y = 0; y < 32; y++) T.set(px.subarray(y * 16, y * 16 + 16), 544 + (96 + y) * 128 + 112);
  T.set(hex(PALETTE), 500);
  return { "AEROVEEDRAMON.MMD": A.save(M, out), "AEROVEEDRAMON.TIM": T, "AEROVEEDRAMON_skeleton.bin": r.sk, "icon.tim": hex(ICON), "digimon.txt": Uint8Array.from(TEXT, (c) => c.charCodeAt(0)) };
}
