// AeroVeedramon: model, posture and special attacks from Digital Card Battle. The rest are the movements of Greymon over that
// posture, with the wings always beating.
import { convert } from "../lib/own.js";
import * as A from "../lib/anim.js";
import { feet, ik } from "../lib/fix.js";
import { cut, steps, fitter } from "../lib/borrow.js";
import { eyes } from "../lib/eyes.js";
import { FIGURES, PALETTE, ICON, TEXT } from "./aeroveedramon_assets.js";

// bones: 1 hips, 2 chest, 3 neck, 4 head, 5 jaw, 6-8 and 9-11 arms, 12-14 and 15-17 legs, 18-20 tail, 21-22 and 23-24 wings
const MAP = [14, 2, 3, 4, 5, 11, 12, 13, 7, 8, 9, 23, 24, 25, 19, 20, 21, 15, 16, 17, 0, 0, 0, 0];
const SCALE = 0.92, SIZE = 0.84;       // as big as MetalGreymon
const EYE = [4, 3, 20, 16];           // place of the eye in its piece of texture; x and width in multiples of 4
const TAIL_BONES = [18, 19, 20], HEAD_BONES = [4, 5], ARM_BONES = [[6, 7, 8], [9, 10, 11]], LEG_BONES = [[12, 13, 14], [15, 16, 17]], WING_BONES = [21, 22, 23, 24];
const { stride, ground, clear, hands, hips, join } = fitter({ map: MAP, size: SIZE, tail: TAIL_BONES, head: HEAD_BONES, arms: ARM_BONES, legs: LEG_BONES, hisLoose: [4, 5, 15, 16, 17] });
const IDLE = [0, 33], WALK = [2, 3, 4, 27, 35, 36], STAND = [1, 14, 15, 16, 17, 18, 19, 34], SICK = [1, 14, 18, 34];
// attacks that come from Greymon: [number here, number in Greymon]
const FROM_GREYMON = [[49, 50], [50, 52], [51, 57], [52, 56], [53, 47], [54, 48], [55, 55]];
// sleeping: frame of the fall where he is lowest, how much lower the body goes, and turns of bones [bone, axis, angle]
const NAP = 21, NAP_DOWN = 40, NAP_TURNS = [[3, 0, 0.3], [4, 0, 0.1], [5, 0, -0.3], [21, 2, -0.7], [23, 2, 0.7]];
const BEAT = 33;        // frames of the standing animation, one beat of the wings

// The wings go on beating as when standing: whole beats, so that an animation that repeats does not jump. They rest while
// the body lies on the ground.
function wings(M, c) {
  const own = M.clips[0], up = [0];
  for (let f = 2; f <= c.N; f++) up.push(up.at(-1) + (c.l[f][1][1] < own.l[1][1][1] * 0.6 ? 1 : 0));
  const all = up.at(-1), beats = Math.max(1, Math.round(all / (BEAT - 1)));
  for (let f = 1; f <= c.N; f++) {
    const g = 1 + (all ? Math.round(up[f - 1] * beats * (BEAT - 1) / all) % (BEAT - 1) : 0);
    for (const b of WING_BONES) { c.r[f][b] = own.r[g][b].slice(); c.l[f][b] = own.l[g][b].slice(); }
  }
  return c;
}
// height of the body in frames taken from an animation that flies: [frame, height over the ground]
const fly = (F, stand, keys) => {
  F.forEach((r, i) => {
    let k = 0;
    while (k < keys.length - 2 && i + 1 > keys[k + 1][0]) k++;
    const [a, x] = keys[k], [b, y] = keys[k + 1];
    r[0][0][1] = stand - (x + (y - x) * Math.max(0, Math.min(1, (i + 1 - a) / (b - a))));
  });
  return F;
};

// He sleeps crouched, with the chin on the ground: on his side, as Greymon, he would lie in the air on top of a wing.
// Every frame is the lowest one of the fall, with the body lower still and the neck and the wings down.
function asleep(M, c, fall, rest) {
  const still = (x) => Array.from({ length: c.N + 1 }, () => x.map((v) => v.slice()));
  const o = { ...c, bytes: undefined, r: still(fall.r[NAP]), l: still(fall.l[NAP]) }, W = A.world(M, o.r[1], o.l[1]);
  const turn = (b, axis, a) => {      // around an axis of the body: 0 = from side to side, 2 = from tail to head
    const Q = A.world(M, o.r[1], o.l[1]), x = [0, 3, 6].map((i) => Q[1].M[i + axis]), s = Math.sin(a / 2);
    o.r[1][b] = A.angles(A.mul(A.tr(Q[M.par[b]].M), A.mul(A.qm([x[0] * s, x[1] * s, x[2] * s, Math.cos(a / 2)]), Q[b].M)), o.r[1][b], 1e-6);
  };
  for (const b of WING_BONES) o.r[1][b] = rest.r[1][b].slice();
  o.l[1][1][1] += NAP_DOWN;
  for (const [b, axis, a] of NAP_TURNS) turn(b, axis, a);
  for (const L of [...LEG_BONES, ...ARM_BONES]) ik(M, o, 1, L, W[L[2]].t, W[L[2]].M);
  o.r = still(o.r[1]); o.l = still(o.l[1]);
  return o;
}

async function shape({ dcb, dw1 }) {
  const m = await dcb.list.find((x) => x.num === 136).load(), y = m.clips[0].trs[1];
  // the standing animation starts with the body up: that is the posture that the other movements are added to
  const idle = [...cut(m, 0, 17, [[1, 24], [17, 48]]), ...cut(m, 0, 17, [[1, 0], [17, 24]]).slice(1)];
  const blade = cut(m, 1, 62, [[1, 0], [6, 5], [14, 22], [22, 43], [34, 86], [39, 100], [44, 108], [50, 114], [62, 114]]);
  for (const f of blade) f[0][0][1] = y + (f[0][0][1] - y) * 0.2;      // the take-off goes too high for the camera of the battles
  // Buster Dive: up as in one attack, down as when it lands in the defense
  const dive = fly([...cut(m, 1, 27, [[1, 0], [6, 7], [14, 22], [20, 36], [24, 101], [27, 114]]), ...cut(m, 7, 20, [[1, 36], [6, 45], [12, 53], [20, 60]])],
    y, [[1, 0], [4, 0], [14, 260], [21, 290], [27, 160], [32, 0], [47, 0]]);
  const r = convert(m, {
    0: { frames: idle, loop: [1, BEAT] },
    40: { frames: fly(cut(m, 4, 41, [[1, 0], [41, 60]]), 0, [[1, 0], [2, 0]]) },
    46: { frames: cut(m, 2, 22, [[1, 31], [6, 44], [9, 52], [12, 62], [22, 76]]), sounds: [[9, 0x437]], move: steps(22, [[1, 0], [6, 0], [9, -90], [12, -90], [20, 0], [22, 0]]) },
    47: { frames: cut(m, 3, 32, [[1, 0], [8, 18], [18, 55], [23, 75], [27, 90], [32, 96]]), sounds: [[4, 0x436], [24, 0x437]] },
    48: { frames: dive, sounds: [[3, 0x436], [25, 0x437]], move: steps(47, [[1, 0], [18, 0], [32, -500], [47, -500]]) },
    56: { frames: blade, sounds: [[4, 0x436], [37, 0x437]] }
  }, { scale: SCALE, moves: 11, spare: { tri: 166, copies: 3, size: EYE.slice(2) } });
  const [gm, gs] = await dw1.list.find((x) => x.num === 5).raw(), G = A.load(gm, gs), M = A.load(r.mmd, r.sk), out = {};
  M.legs = LEG_BONES;
  const bring = (c, skip = []) => clear(M, clear(M, ground(M, wings(M, A.transfer(M, G, MAP, c, SIZE)), G, c, skip), 18, TAIL_BONES, 1.4), 4, HEAD_BONES, 1.2);
  for (const k in G.clips) if (k < 46) out[k] = bring(G.clips[k]);
  for (const [to, from] of FROM_GREYMON) out[to] = bring(G.clips[from]);
  const rest = { ...M.clips[0], bytes: undefined }, his = G.clips[0];
  for (const k of IDLE) out[k] = { ...rest, sounds: out[k].sounds };
  for (const k of WALK) out[k] = clear(M, hands(M, stride(M, out[k], rest, G, G.clips[k], his, 0.9)), 18, TAIL_BONES, 1.4);
  for (const k of STAND) out[k] = clear(M, hands(M, hips(M, feet(M, bring(G.clips[k], ARM_BONES.flat()), { rest }), rest, G, G.clips[k], his, SICK.includes(k) ? 0.5 : 1)), 18, TAIL_BONES, 1.4, -14);
  for (const c of Object.values(out)) for (const p of c.loops) if (p.e <= c.N) for (let b = 1; b < M.n; b++) { c.r[p.e][b] = c.r[p.s][b].slice(); c.l[p.e][b] = c.l[p.s][b].slice(); }
  const guard = { r: rest.r[1], l: rest.l[1] };
  out[40] = { ...join(M, M.clips[40], guard, 3, 6, true), sounds: G.clips[40].sounds };
  out[46] = join(M, M.clips[46], guard, 4, 7, true);
  out[9] = { ...clear(M, join(M, asleep(M, out[9], M.clips[40], rest), guard, 16, 0, true), 18, TAIL_BONES, 1.4), sounds: out[9].sounds };
  out[47] = join(M, M.clips[47], guard, 5, 6, true);
  out[48] = join(M, M.clips[48], guard, 4, 6, false);
  out[56] = join(M, M.clips[56], guard, 5, 11, false);
  eyes(r, out, G, { from: FROM_GREYMON, box: EYE, inside: [6, 7, 8, 9, 10, 11], line: 5, skin: 3, shade: 4, half: (t) => 6 + 1.5 * Math.sin(Math.PI * t), shut: (t) => 7.5 + 4 * Math.sin(Math.PI * t) });
  return { M, G, r, out };
}

// discs: { dw1: {disc, list}, dcb: {list} }. Returns { file name: bytes }. The voice is the one of Greymon (`body`).
export async function build({ dcb, dw1 }, step) {
  const { M, r, out } = await shape({ dcb, dw1 }), T = r.tim;
  step(0.7);
  const hex = (h) => Uint8Array.from(h.match(/../g), (x) => parseInt(x, 16)), px = hex(FIGURES);
  for (let y = 0; y < 32; y++) T.set(px.subarray(y * 16, y * 16 + 16), 544 + (96 + y) * 128 + 112);
  T.set(hex(PALETTE), 500);
  return { "AEROVEEDRAMON.MMD": A.save(M, out), "AEROVEEDRAMON.TIM": T, "AEROVEEDRAMON_skeleton.bin": r.sk, "icon.tim": hex(ICON), "digimon.txt": Uint8Array.from(TEXT, (c) => c.charCodeAt(0)) };
}
