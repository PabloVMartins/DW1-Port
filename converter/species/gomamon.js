// Gomamon: model, standing, the finisher, the hit from behind and the victory from Digital Card Battle; the attacks and getting up from Digimon World 2; the
// ones that need his own way to lie, clap or guard are written by hand (gomamon_moves.js). The rest are movements of Patamon, with the body kept low.
import { convert } from "../lib/own.js";
import { reorder, reroot } from "../lib/order.js";
import * as A from "../lib/anim.js";
import { cut, fitter, slerp } from "../lib/borrow.js";
import { eyes } from "../lib/eyes.js";
import { picture, bytes } from "../lib/soft.js";
import { scene } from "../lib/scene.js";
import { moves } from "./gomamon_moves.js";
import { FIGURES, PALETTE, ICON, TEXT } from "./gomamon_assets.js";

// bones: 1 hips, 2 chest, 3 head, 4-5 mane, 6-9 and 10-13 ears, 14-15 and 16-17 arms, 18 and 19 hind flippers, 20-21 tail
const ORDER = [0, 20, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 19, 18];
const MAP = TEXT.match(/^map = (.*)$/m)[1].trim().split(/\s+/).map(Number);       // of Patamon
const PATAMON = 31, SCALE = 0.86, SIZE = 0.8;      // SCALE: of the model; SIZE: of the movements of Patamon
const WORLD2 = { parents: [-1, 0, 0, 0, 0, 4, 5, 4, 7, 4, 9, 9], scale: 0.168, map: [1, 5, 10, -1, -1, 12, -1, -1, -1, 11, -1, -1, -1, 8, 9, 6, 7, 3, 4, 2, -1] };
const RELEASE = { 46: 20, 47: 13, 48: 11, 49: 23, 50: 16, 51: 46 };       // frame on which the effect of each attack leaves (timed with the battle code)
const EYE = [4, 8, 40, 40], EYE_TRIANGLE = 120;     // place of the eye in its piece of texture; x and width in multiples of 4
const LIDS = { 20: 1, 28: 2, 36: 3 };              // where Patamon has his sad, closed and smiling eyes
const HIS = { 6: 1, 10: 1, 14: 0, 18: 0, 22: 0 };  // his mouths: 0 closed, 1 open
const FACE = {       // [frame, eye, mouth] where the movement is not his
  3: [[1, 1, 0]], 8: [[1, 0, 0], [4, 0, 1], [6, 0, 2], [20, 3, 0], [26, 3, 1], [29, 3, 0], [34, 3, 1], [37, 3, 0], [42, 3, 1], [45, 3, 0], [51, 0, 0]], 9: [[1, 0, 0], [6, 1, 1], [9, 2, 2], [18, 2, 1], [21, 1, 0], [29, 2, 0]],
  11: [[1, 0, 0], [5, 3, 1], [30, 0, 0]], 12: [[1, 0, 0], [3, 0, 1], [12, 0, 0], [16, 1, 0], [29, 0, 0]], 19: [[1, 0, 0], [5, 1, 0], [14, 0, 0]], 24: [[1, 0, 0]], 25: [[1, 0, 0], [6, 1, 0], [14, 0, 0]],
  37: [[1, 2, 0]], 40: [[1, 0, 0], [2, 2, 1], [12, 2, 0], [30, 1, 0], [38, 0, 0]],
  41: [[1, 0, 0], [3, 2, 1], [10, 1, 0], [34, 0, 0]], 42: [[1, 0, 0], [6, 3, 1], [52, 0, 0]], 43: [[1, 0, 0], [2, 1, 1], [12, 1, 0], [20, 2, 0]], 44: [[1, 2, 0], [10, 1, 0], [18, 0, 0]],
  51: [[1, 0, 0], [50, 1, 0], [58, 0, 1], [80, 0, 0]]
};
for (const k of [46, 47, 48, 49, 50]) FACE[k] = [[1, 0, 0], [RELEASE[k] - 3, 0, 1], [RELEASE[k] + 9, 0, 0]];      // he shouts as he strikes
const LOOSE = [4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 20, 21], MANE = LOOSE.slice(0, 10), LIMBS = [14, 15, 16, 17, 18, 19];
const { join } = fitter({ map: MAP, size: SIZE, tail: [20, 21], head: [], arms: [], legs: [], hisLoose: [4, 5, 6, 7, 8, 9] });
const STEEP = { 2: 0.45, 4: 0.4, 27: 0.45, 35: 0.45, 36: 0.4 }, CALM = 0.7;      // how much of the lean of Patamon he keeps

const lowest = (M, W, skip) => { let y = -1e9; for (let b = 1; b < M.n; b++) if (!skip.includes(b)) for (const p of M.V[b]) y = Math.max(y, A.ap(W[b].M, p)[1] + W[b].t[1]); return y; };
const fresh = (c) => ({ ...c, bytes: undefined, r: c.r.map((f) => f.map((x) => x.slice())), l: c.l.map((f) => f.map((x) => x.slice())) });
// The hips lean only part of what the lender does; `floor`: the body touches the ground in every frame, or only never goes below it
function low(M, c, rest, lean, floor) {
  const o = fresh(c), want = lowest(M, A.world(M, rest.r[1], rest.l[1]), LOOSE);
  for (let f = 1; f <= c.N; f++) {
    if (lean < 1) for (const b of [1, 2]) o.r[f][b] = slerp(rest.r[1][b], c.r[f][b], lean, f > 1 ? o.r[f - 1][b] : rest.r[1][b]);
    const d = want - lowest(M, A.world(M, o.r[f], o.l[f]), LOOSE);
    if (floor || d < 0) o.l[f][1][1] += Math.round(d);
  }
  return o;
}
// Walking and running: he goes in hops. The body only advances while he is in the air and stays where it is while he touches the ground,
// and in the whole cycle covers the same ground as the lender, or he would be left behind the player.
const HOPS = { 2: 34, 4: 60, 35: 34, 36: 60 };     // height of the hop
function hop(M, c, high) {
  const o = fresh(c), T = c.N - 1, D = c.l[c.N][0][2], first = Math.round(T * 0.2), last = Math.round(T * 0.8), n = last - first;
  const go = (f) => Math.max(0, Math.min(1, (f - first) / n));
  for (let f = 0; f <= T; f++) {
    const k = go(f);
    o.l[f + 1][0][2] = Math.round(D * k);
    o.l[f + 1][1][1] -= Math.round(high * 4 * k * (1 - k));
    // on the ground the limbs keep the pose in which they landed
    if (f < first || f > last) for (const b of [1, 2, ...LIMBS]) o.r[f + 1][b] = rest0(M)[b].slice();
  }
  return o;
}
const rest0 = (M) => M.clips[0].r[1];
const closed = (M, c) => { for (const p of c.loops) if (p.e <= c.N) for (let b = 1; b < M.n; b++) { c.r[p.e][b] = c.r[p.s][b].slice(); c.l[p.e][b] = c.l[p.s][b].slice(); } return c; };

// The mouth of the model opens: under the line of the lips, a dark inside with the same line around it. Half of it, as the texture is
// mirrored in the middle of the face. To take food it opens a lot more, and then the lips go up as well: they are in a piece of texture of
// their own (`above`), over the one of the others. Returns swap(frame, version): 0 closed, 1 open, 2 wide
const MOUTH = { x: 48, width: 24, below: [24, 20], above: [8, 16], room: [[224, 0], [224, 20], [216, 40]], higher: [[200, 112], [216, 60]], palette: 7, line: 13, dark: [15, 14, 3, 5], lips: 27, open: [17, 12], up: 7, wide: [22, 30, 13] };
function mouth(T, [sx, sy, sw, sh]) {
  const { x: X, width: W, below, above, room, higher, lips, open, up, wide } = MOUTH, at = (x, y) => 544 + (y * 256 + x >> 1), get = (x, y) => T[at(x, y)] >> (x & 1) * 4 & 15;
  const put = (x, y, c) => { const o = at(x, y), k = (x & 1) * 4; T[o] = T[o] & ~(15 << k) | c << k; };
  const [ink, r, g, b] = MOUTH.dark, o = 20 + (MOUTH.palette * 16 + ink) * 2, c = r | g << 5 | b << 10;
  if (T[o] | T[o + 1]) throw new Error("no room for the color of the mouth");
  T[o] = c & 255; T[o + 1] = c >> 8;
  for (let y = 0; y < sh; y++) for (let x = 0; x < sw; x++) put(sx + x, sy + y, 0);      // the last copy of the eye is not used: room for the wide mouth
  const own = Array.from({ length: 48 }, (_, y) => Array.from({ length: W }, (_2, x) => get(X + x, y)));
  const color = [(x, y) => own[y][x], (x, y) => {
    const d = Math.hypot((x + 0.5) / open[0], (y - lips) / open[1]);
    return y < lips || d > 1 ? own[y][x] : d > 1 - 1.8 / open[1] || y < lips + 1 ? MOUTH.line : ink;
  }, (x, y) => {
    if (y < lips - up) return own[y + up][x];
    const d = Math.hypot((x + 0.5) / wide[0], (y - wide[1]) / wide[2]), edge = y * 44 / 47 - 1 - x;      // it stays inside the triangle of the muzzle
    return d > 1 || edge < 0 ? own[Math.max(y, lips + 1)][x] : d > 0.87 || edge < 2 || y < lips - up + 1 ? MOUTH.line : ink;
  }];
  const draw = ([x0, y0], [from, H], v) => {
    for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) { if (get(x0 + x, y0 + y)) throw new Error("no room for the mouth"); put(x0 + x, y0 + y, color[v](x, from + y)); }
  };
  room.forEach((q, v) => draw(q, below, v)); draw(higher[0], above, 0); draw(higher[1], above, 2);
  const copy = (f, [x, y], [to, H]) => ({ f, b: [y, x / 4, H, W / 4, to, X / 4] });
  return (f, v) => [copy(f, room[v], below), copy(f, higher[v === 2 ? 1 : 0], above)];
}

export async function shape({ dcb, dw1, dw2 }) {
  const m = reorder(await dcb.list.find((x) => x.num === 146).load(), ORDER);
  const r = convert(m, {
    0: { frames: cut(m, 0, 41, [[1, 0], [41, 48]]), loop: [1, 41] },
    41: { frames: cut(m, 4, 40, [[1, 0], [40, 58]]) },
    42: { frames: cut(m, 6, 60, [[1, 0], [30, 60], [60, 174]]) },
    51: { frames: cut(m, 1, 92, [[1, 11], [92, 147.5]]) }
  }, { moves: 6, scale: SCALE, spare: { tri: EYE_TRIANGLE, copies: 5, size: EYE.slice(2) } });
  const M = A.load(r.mmd, r.sk), rest = M.clips[0], [gm, gs] = await dw1.list.find((x) => x.num === PATAMON).raw(), G = A.load(gm, gs), out = {};
  for (const k in G.clips) if (+k < 46) out[k] = closed(M, low(M, A.transfer(M, G, MAP, G.clips[k], SIZE), rest, STEEP[k] ?? CALM, true));
  for (const k in HOPS) {
    const c = hop(M, out[k], HOPS[k]), T = c.N - 1, a = Math.round(T * 0.2) + 1, z = Math.round(T * 0.8) + 1, was = fresh(c);
    // from the pose on the ground to the one of the hop, and back
    for (let f = a; f <= z; f++) { const w = Math.min(1, (f - a) / 3, (z - f) / 3); if (w < 1) for (const b of [1, 2, ...LIMBS]) c.r[f][b] = slerp(rest.r[1][b], was.r[f][b], w, rest.r[1][b]); }
    const want = lowest(M, A.world(M, rest.r[1], rest.l[1]), LOOSE);
    for (let f = 1; f <= c.N; f++) { const k2 = Math.max(0, Math.min(1, (f - a) / (z - a))), up = HOPS[k] * 4 * k2 * (1 - k2); if (f <= a || f >= z) c.l[f][1] = rest.l[1][1].slice(); else c.l[f][1][1] += Math.round(want - up - lowest(M, A.world(M, c.r[f], c.l[f]), LOOSE)); }
    out[k] = closed(M, c);
  }
  // World 2: two skeletons, the chest is hung from the hips
  const w = reroot(await dw2.list.find((x) => x.num === 182).load(), WORLD2.parents.map((_, i) => i), WORLD2.parents);
  const take = (id, N, keys) => cut(w, w.clips.findIndex((c) => c.id === id), N, keys), whole = (id, N) => take(id, N, [[1, 0], [N, w.clips.find((c) => c.id === id).n - 1]]);
  const W2 = {
    0: whole(0, 2), 44: take(90, 24, [[1, 0], [24, 28]]),
    // attacks: he draws back and strikes with the head (50: at 46; 70: at 45) or lifts the arms (80: at 57) on the frame of the effect
    46: take(50, 40, [[1, 0], [16, 39], [20, 46], [30, 52], [40, 72]]), 47: take(80, 40, [[1, 24], [13, 57], [28, 60], [40, 69]]), 48: take(80, 40, [[1, 24], [11, 57], [28, 60], [40, 69]]),
    49: take(50, 40, [[1, 0], [10, 30], [19, 40], [23, 46], [32, 52], [40, 72]]), 50: take(70, 40, [[1, 16], [12, 39], [16, 45], [27, 52], [40, 67]])
  };
  const keys = Object.keys(W2), q = convert(w, Object.fromEntries(keys.map((k, i) => [i, { frames: W2[k] }])), { scale: WORLD2.scale });
  const H = A.load(q.mmd, q.sk), guard = { r: rest.r[1], l: rest.l[1] };
  const like = (k, N) => G.clips[k].sounds.map((t) => ({ ...t, f: Math.max(1, Math.round(A.place(G.clips[k].N, N, t.f))) }));
  keys.forEach((k, i) => {
    if (+k < 46) return;
    const c = low(M, A.transfer(M, H, WORLD2.map, H.clips[i], 1), rest, 1, false);
    out[k] = { ...join(M, c, guard, 3, 6, false), sounds: [{ f: 4, s: 0x436 }, { f: RELEASE[k] - 1, s: 0x437 }] };
  });
  Object.assign(out, moves(M, guard, rest, like));
  // getting up starts where the defeat ends, and also ends the blow from the front. The mane may go into the ground, as it is under him
  const ref = (c, f) => ({ r: c.r[f], l: c.l[f] }), up = low(M, A.transfer(M, H, WORLD2.map, H.clips[keys.indexOf("44")], 1), rest, 1, true);
  out[44] = { ...low(M, join(M, join(M, up, guard, 0, 5, false), ref(out[43], 30), 6, 0, false), rest, 1, true), sounds: like(44, 24) };
  for (let f = 1; f <= 24; f++) { const y = lowest(M, A.world(M, out[44].r[f], out[44].l[f]), MANE) - 3; if (y > 0) out[44].l[f][1][1] -= Math.round(y); }      // but not the tail
  out[40] = { ...out[40], N: 43, r: [...out[40].r, ...out[44].r.slice(1)], l: [...out[40].l, ...out[44].l.slice(1)], sounds: like(40, 43) };
  out[0] = { ...rest, sounds: [] };
  out[33] = { ...fresh(rest), sounds: [] };
  for (const [k, sounds] of [[41, like(41, 40)], [42, like(42, 60)], [51, [{ f: 8, s: 0x436 }, { f: RELEASE[51] - 1, s: 0x437 }]]])
    out[k] = { ...join(M, low(M, M.clips[k], rest, 1, false), guard, 3, 6, false), sounds };
  // his eyes and his mouth, at the same moment of each movement
  const looks = { clips: {} }, talk = {};
  for (const k in out) {
    const his = FACE[k] ? [] : G.clips[k < 46 ? k : 46].tex, at = (t) => Math.max(1, Math.round(A.place(G.clips[k < 46 ? k : 46].N, out[k].N, t.f)));
    const lid = Object.fromEntries(Object.entries(LIDS).map(([x, v]) => [v, +x]));
    looks.clips[k] = { tex: FACE[k] ? FACE[k].map(([f, e]) => ({ f, b: [0, lid[e] ?? 0] })) : his.filter((t) => t.b[0] === 0).map((t) => ({ ...t, f: at(t) })) };
    talk[k] = FACE[k] ? FACE[k].map(([f, , v]) => [f, v]) : his.filter((t) => t.b[0] === 40).map((t) => [at(t), HIS[t.b[1]] ?? 0]);
  }
  eyes(r, out, looks, { from: Object.keys(out).map((k) => [k, k]), kind: LIDS, box: EYE, inside: [9, 10, 13, 14, 15], line: 10, skin: 2, shade: 6, half: (t) => 17 - 4 * t, shut: (t) => 22 + 8 * Math.sin(Math.PI * t), smile: (t) => 28 - 12 * Math.sin(Math.PI * t) });
  const swap = mouth(r.tim, r.eye[5]);
  for (const k in out) out[k].tex = [...out[k].tex, ...talk[k].filter((x, i) => !i || x[1] !== talk[k][i - 1][1]).flatMap(([f, v]) => swap(f, v))].sort((a, b) => a.f - b.f);
  return { M, r, out };
}

// Marching Fishes: scripts 1024 and 2002 of the disc. The movement above starts at frame 22 of the first one, three of its frames in each of
// ours; the second one starts at 250 and its first fish strikes 9 frames later, which is our frame 80 (`EFFECTS` in finishers.c)
const FISHES = { model: 146, cast: 1024, hit: 2002, from: 22, join: 250, strike: 9, last: 78, splash: 150, burst: 200,
  leaps: [[216, 259, 0, 0], [219, 264, 30, 25], [225, 273, 45, -30], [222, 268, -30, 25], [228, 277, -45, -30]] };

export async function build(discs, step) {
  const { M, r, out } = await shape(discs);
  step(0.7);
  return { "GOMAMON.MMD": A.save(M, out), "GOMAMON.TIM": picture(r.tim, bytes(FIGURES), bytes(PALETTE)), "GOMAMON_skeleton.bin": r.sk, "icon.tim": bytes(ICON), "finisher.bin": await scene(discs.dcb, FISHES), "digimon.txt": Uint8Array.from(TEXT, (c) => c.charCodeAt(0)) };
}
