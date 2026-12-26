// Veedramon: model and special attacks from Digital Card Battle. The rest are the animations of Greymon, whose
// skeleton has the same joints in almost the same places.
import { convert } from "../lib/own.js";
import { reorder } from "../lib/order.js";
import * as A from "../lib/anim.js";
import { feet } from "../lib/fix.js";
import { cut, steps, fitter } from "../lib/borrow.js";
import { FIGURES, PALETTE, ICON, TEXT } from "./veedramon_assets.js";

const ORDER = [10, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 11, 12, 13, 14, 15, 16, 17, 18, 19];
// bones: 1 hips, 2 chest, 3 neck, 4 head, 5 jaw, 6-8 and 9-11 arms, 12-14 tail, 15-17 and 18-20 legs
const MAP = [14, 2, 3, 4, 5, 7, 8, 9, 11, 12, 13, 15, 16, 17, 19, 20, 21, 23, 24, 25];
const SCALE = 0.97;
const TAIL = [Math.sin(Math.PI / 14), 0, 0, Math.cos(Math.PI / 14)];      // raised 26 degrees, as in Greymon
const EYE = [4, 6, 28, 18];       // place of the eye in its piece of texture; x and width in multiples of 4
const WALK = [2, 3, 4, 27, 35, 36], STAND = [1, 14, 15, 16, 17, 18, 19, 34], SICK = [1, 14, 18, 34];
// attacks that come from Greymon: [number here, number in Greymon]
const FROM_GREYMON = [[48, 53], [49, 46], [50, 48], [51, 49], [52, 50], [53, 51], [54, 54], [55, 55]];

const TAIL_BONES = [12, 13, 14], HEAD_BONES = [4, 5], ARM_BONES = [[6, 7, 8], [9, 10, 11]], LEG_BONES = [[15, 16, 17], [18, 19, 20]], SIZE = 0.97;
const { ground, clear, waist, hands, hips, join } = fitter({ map: MAP, size: SIZE, tail: TAIL_BONES, head: HEAD_BONES, arms: ARM_BONES, legs: LEG_BONES, hisLoose: [4, 5, 15, 16, 17] });

async function shape({ dcb, dw1 }) {
  const m = reorder(await dcb.list.find((x) => x.num === 128).load(), ORDER);
  const rest = m.rest.map((t, b) => [b ? t.slice() : [0, t[1], 0], b === 11 ? TAIL : [0, 0, 0, 1]]);
  const r = convert(m, {
    0: { frames: [rest, rest] },
    46: { frames: cut(m, 2, 18, [[1, 40], [4, 44], [7, 54], [10, 58], [18, 68]]), sounds: [[7, 0x437]], move: steps(18, [[1, 0], [4, 0], [7, -80], [10, -80], [16, 0], [18, 0]]) },
    47: { frames: cut(m, 2, 24, [[1, 72], [7, 84], [11, 96], [15, 98], [24, 98]]), sounds: [[4, 0x436], [11, 0x437]], move: steps(24, [[1, 0], [6, 0], [11, -170], [15, -170], [23, 0], [24, 0]]) },
    56: { frames: cut(m, 1, 60, [[1, 40], [9, 52], [15, 62], [27, 76], [34, 96], [38, 106], [44, 116], [60, 116]]), sounds: [[11, 0x436], [36, 0x437]] }
  }, { scale: SCALE, moves: 11, spare: { tri: 66, copies: 3, size: EYE.slice(2) } });
  const [gm, gs] = await dw1.list.find((x) => x.num === 5).raw(), G = A.load(gm, gs), M = A.load(r.mmd, r.sk), out = {};
  M.legs = LEG_BONES;
  const bring = (c, skip = []) => clear(M, clear(M, ground(M, waist(M, A.transfer(M, G, MAP, c, SIZE)), G, c, skip), 12, TAIL_BONES, 1.4), 4, HEAD_BONES, 1.2);
  for (const k in G.clips) if (k < 46) out[k] = bring(G.clips[k]);
  for (const [to, from] of FROM_GREYMON) out[to] = bring(G.clips[from]);
  for (const k of WALK) out[k] = feet(M, out[k], { rest: out[0], plant: false });
  for (const k of STAND) out[k] = clear(M, hands(M, hips(M, feet(M, bring(G.clips[k], ARM_BONES.flat()), { rest: out[0] }), out[0], G, G.clips[k], G.clips[0], SICK.includes(k) ? 0.5 : 1)), 12, TAIL_BONES, 1.4, -14);
  for (const c of Object.values(out)) for (const p of c.loops) if (p.e <= c.N) for (let b = 1; b < M.n; b++) { c.r[p.e][b] = c.r[p.s][b].slice(); c.l[p.e][b] = c.l[p.s][b].slice(); }
  const guard = { r: out[33].r[1], l: out[33].l[1] };
  out[46] = join(M, waist(M, M.clips[46]), guard, 3, 5, true);
  out[47] = join(M, waist(M, M.clips[47]), guard, 4, 8, false);
  out[56] = join(M, waist(M, M.clips[56]), guard, 6, 9, true);
  eyes(r, out, G);
  return { M, G, r, out };
}

// discs: { dw1: {disc, list}, dcb: {list} }. Returns { file name: bytes }. The voice is the one of Greymon (`body`).
export async function build({ dcb, dw1 }, step) {
  const { M, r, out } = await shape({ dcb, dw1 }), T = r.tim;
  step(0.7);
  const hex = (h) => Uint8Array.from(h.match(/../g), (x) => parseInt(x, 16)), px = hex(FIGURES);
  for (let y = 0; y < 32; y++) T.set(px.subarray(y * 16, y * 16 + 16), 544 + (96 + y) * 128 + 112);
  T.set(hex(PALETTE), 500);
  return { "VEEDRAMON.MMD": A.save(M, out), "VEEDRAMON.TIM": T, "VEEDRAMON_skeleton.bin": r.sk, "icon.tim": hex(ICON), "digimon.txt": Uint8Array.from(TEXT, (c) => c.charCodeAt(0)) };
}

// Three versions of the eye (open, drooping, closed), made with the colors it already has, in the room left by the atlas.
// They change at the same moments as in the animation of Greymon that is being used.
function eyes({ tim: T, eye }, out, G) {
  const [X, Y] = [eye[0][0] + EYE[0], eye[0][1] + EYE[1]], [, , W, H] = EYE, at = (x, y) => 544 + (y * 256 + x >> 1), LINE = 5, SKIN = 2, SHADE = 3;
  const get = (x, y) => T[at(x, y)] >> (x & 1) * 4 & 15, put = (x, y, c) => { const o = at(x, y), k = (x & 1) * 4; T[o] = T[o] & ~(15 << k) | c << k; };
  const img = Array.from({ length: H }, (_, y) => Array.from({ length: W }, (_2, x) => get(X + x, Y + y))), inside = [5, 6, 7, 8, 9, 10, 12], col = [];
  for (let x = 0; x < W; x++) {
    const ys = [];
    for (let y = 1; y < H; y++) if (inside.includes(img[y][x])) ys.push(y);
    if (ys.length > 2) col.push([x, ys[0], ys.at(-1)]);
  }
  const x0 = col[0][0], x1 = col.at(-1)[0], lid = (line, shut) => {
    const o = img.map((r) => r.slice());
    for (const [x, a, b] of col) {
      const L = Math.round(Math.max(a, Math.min(b - 1, line((x - x0) / (x1 - x0)))));
      for (let y = a; y <= b; y++) if (y < L) o[y][x] = y === L - 1 ? SHADE : SKIN; else if (y < L + 2) o[y][x] = LINE; else if (shut) o[y][x] = SKIN;
    }
    return o;
  };
  [img, lid((t) => 7 + 1.5 * Math.sin(Math.PI * t)), lid((t) => 9 + 4 * Math.sin(Math.PI * t), true)].forEach((I, k) => {
    I.forEach((r, y) => r.forEach((c, x) => put(eye[k + 1][0] + x, eye[k + 1][1] + y, c)));
  });
  const KIND = { 20: 1, 30: 2 }, from = Object.fromEntries(FROM_GREYMON), swap = (f, k) => ({ f, b: [eye[k + 1][1], eye[k + 1][0] / 4, H, W / 4, Y, X / 4] });
  for (const k in out) {
    const d = G.clips[from[k] || (k < 46 ? k : -1)], L = [];
    let was = -1;
    for (const t of d ? d.tex : []) {
      const q = KIND[t.b[1]] || 0;
      if (q !== was) L.push(swap(t.f, q));
      was = q;
    }
    out[k].tex = L.length ? L : [swap(1, 0)];
  }
}
