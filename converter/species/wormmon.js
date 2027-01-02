// Wormmon: model, faces and the movements of battle from Digimon Rumble Arena; the finisher, with its net, from Digital Card Battle. The
// everyday movements that neither has are of Kunemon, who has the same body: a chain of rings with a big head at one end.
import { convert } from "../lib/own.js";
import { reorder } from "../lib/order.js";
import * as A from "../lib/anim.js";
import { qmul } from "../lib/psx.js";
import { cut, fitter, slerp } from "../lib/borrow.js";
import { picture, bytes } from "../lib/soft.js";
import { scene } from "../lib/scene.js";
import { FIGURES, PALETTE, ICON, TEXT } from "./wormmon_assets.js";

// bones: 1 middle, 2 and 3 the rings up to the head, 4 head, 5 and 6 the rings behind, 7 tail, 8-12 and 13-17 legs, 18-19 and 20-21 antennae
const MAP = TEXT.match(/^map = (.*)$/m)[1].trim().split(/\s+/).map(Number);       // of Kunemon
const KUNEMON = 32, SCALE = 1.05, SIZE = 0.85, LOOSE = [18, 19, 20, 21];
const CARD = { num: 149, scale: 0.8, order: [15, 12, 18, 9, 19, 0, 20, 13, 14, 16, 17, 10, 11, 3, 4, 5, 6, 7, 8, 21, 22, 1, 2],
  map: [1, 2, 4, 6, 3, 5, 7, 12, 8, 10, -1, -1, 13, 9, 11, -1, -1, 14, 15, 17, 18] };
// frame on which the effect of each technique leaves, from the scripts of the disc
const RELEASE = { 46: 8, 47: 12, 48: 12, 49: 15, 50: 65 }, FINISH = 50;

const ref = (c, f) => ({ r: c.r[f], l: c.l[f] });
const fresh = (c) => ({ ...c, bytes: undefined, r: c.r.map((f) => f.map((x) => x.slice())), l: c.l.map((f) => f.map((x) => x.slice())), loops: c.loops.map((p) => ({ ...p })), sounds: [], tex: [] });
const lowest = (M, W) => { let y = -1e9; for (let b = 1; b < M.n; b++) if (!LOOSE.includes(b)) for (const p of M.V[b]) y = Math.max(y, A.ap(W[b].M, p)[1] + W[b].t[1]); return y; };
const ease = (k) => k <= 0 ? 0 : k >= 1 ? 1 : k * k * (3 - 2 * k);

// World 1 faces -z, Rumble Arena the other way
function about(m) {
  const n = m.bones.length;
  for (const c of m.clips) for (let f = 0; f < c.n; f++) for (let b = 0; b < n; b++) if (m.bones[b].parent < 0) {
    const o = (f * n + b) * 10, T = c.trs, q = qmul([0, 1, 0, 0], [...T.subarray(o + 3, o + 7)]);
    T[o] = -T[o]; T[o + 2] = -T[o + 2]; T.set(q, o + 3);
  }
  return m;
}
// clips one after the other, each going into the next over `mix` frames
function chain(list, mix) {
  const o = { N: 0, r: [], l: [], loops: [], sounds: [], tex: [] };
  list.forEach((c, i) => {
    const from = i ? ref(o, o.N) : null;
    for (let f = 1; f <= c.N; f++) {
      const k = i ? ease(f / (mix + 1)) : 1;
      o.N++;
      o.r[o.N] = c.r[f].map((x, b) => k < 1 ? slerp(from.r[b], x, k, o.r[o.N - 1][b]) : x.slice());
      o.l[o.N] = c.l[f].map((x, b) => x.map((v, j) => Math.round(from ? from.l[b][j] + (v - from.l[b][j]) * k : v)));
    }
  });
  return o;
}
const part = (c, a, z = c.N) => ({ ...c, N: z - a + 1, r: [undefined, ...c.r.slice(a, z + 1)], l: [undefined, ...c.l.slice(a, z + 1)] });
const hold = (c, n) => ({ ...c, N: n, r: Array(n + 1).fill(c.r[c.N]), l: Array(n + 1).fill(c.l[c.N]) });      // stays in the last pose
const closed = (M, c) => { const o = fresh(c); for (let b = 1; b < M.n; b++) { o.r[c.N][b] = o.r[1][b].slice(); o.l[c.N][b] = o.l[1][b].slice(); } o.loops = [{ s: 1, e: c.N, c: 255 }]; return o; };
// He is on the ground or as much above it as in the disc (`high`: how much of it), never in it
function settle(M, c, high = 1) {
  const o = fresh(c);
  for (let f = 1; f <= c.N; f++) { const y = lowest(M, A.world(M, c.r[f], c.l[f])); o.l[f][1][1] += Math.round((y < 0 ? y * high : 0) - y); }
  return { ...o, sounds: c.sounds, tex: c.tex };
}
// Lying down, only the big head touched the ground, with the thinner rings in the air behind it. Every ring comes down to the ground here (with
// its legs): how much each one turns is found in the frame `at`, where he lies still, and `k(frame)` says how much of it he has done
const RINGS = [1, 2, 3, 4, 5, 6, 7];
function lie(M, c, at, k) {
  const o = fresh(c), ring = (b) => { while (b > 7) b = M.par[b]; return b; }, own = RINGS.map((b) => { const l = []; for (let j = 1; j < M.n; j++) if (!LOOSE.includes(j) && ring(j) === b) l.push(j); return l; });
  const about = ([x, , z], a) => { const s = Math.sin(a), n = Math.cos(a), d = 1 - n; return [n + x * x * d, -z * s, x * z * d, z * s, n, -x * s, x * z * d, x * s, n + z * z * d]; };
  const across = (W) => { const x = W[4].t[0] - W[7].t[0], z = W[4].t[2] - W[7].t[2], n = Math.hypot(x, z); return [z / n, 0, -x / n]; };
  const W0 = A.world(M, c.r[at], c.l[at]), axis = across(W0), P = own.map((l) => l.flatMap((j) => M.V[j].map((p) => A.ap(W0[j].M, p).map((v, i) => v + W0[j].t[i]))).map((p) => p)), turn = RINGS.map(() => 0);
  const gaps = () => {                                             // how far each ring is above the lowest one
    const R = turn.map((a) => about(axis, a)), T = [], y = [];
    for (const b of RINGS) {
      const from = W0[b].t, up = M.par[b], d = up ? A.ap(R[up - 1], from.map((v, i) => v - W0[up].t[i])) : from, t = T[b] = up ? d.map((v, i) => v + T[up][i]) : from, m = R[b - 1];
      let hi = -1e9;
      for (const p of P[b - 1]) hi = Math.max(hi, m[3] * (p[0] - from[0]) + m[4] * (p[1] - from[1]) + m[5] * (p[2] - from[2]) + t[1]);
      y.push(hi);
    }
    const floor = Math.max(...y);
    return y.map((v) => floor - v);
  };
  const cost = () => gaps().reduce((n, g) => n + g * g, 0) + RINGS.reduce((n, b) => n + 900 * (turn[b - 1] - (M.par[b] ? turn[M.par[b] - 1] : 0)) ** 2, 0);
  let best = cost();
  for (let step = 0.16; step > 0.004; step /= 2) for (let pass = 0; pass < 4; pass++) for (const b of RINGS) for (const s of [step, -step]) {
    // a ring takes with it the ones that hang from it
    const with_ = RINGS.filter((j) => { while (j > b) j = M.par[j]; return j === b; }), was = turn.slice();
    with_.forEach((j) => { turn[j - 1] += s; });
    const now = cost();
    if (now < best) best = now; else was.forEach((v, i) => { turn[i] = v; });
  }
  for (let f = 1; f <= c.N; f++) {
    const u = k(f);
    if (!u) continue;
    const W = A.world(M, c.r[f], c.l[f]), ax = across(W), N = W.map((w, b) => b && b <= 7 ? A.mul(about(ax, turn[b - 1] * u), w.M) : w.M);
    for (const b of RINGS) { const up = N[M.par[b]], m = A.mul([up[0], up[3], up[6], up[1], up[4], up[7], up[2], up[5], up[8]], N[b]); o.r[f][b] = A.angles(m, f > 1 ? o.r[f - 1][b] : c.r[f][b]); }
    const y = lowest(M, A.world(M, o.r[f], o.l[f]));
    o.l[f][1][1] -= Math.round(y * u);
    // an antenna that would go into the ground lies on it
    for (const b of [18, 20]) for (let n = 0; n < 30; n++) {
      const w = A.world(M, o.r[f], o.l[f]), P = [b, b + 1].flatMap((j) => M.V[j].map((p) => A.ap(w[j].M, p).map((v, i) => v + w[j].t[i]))), tip = P.reduce((t, p) => p[1] > t[1] ? p : t);
      if (tip[1] <= 3) break;
      const x = tip[0] - w[b].t[0], z = tip[2] - w[b].t[2], l = Math.hypot(x, z) || 1, R = A.mul(about([-z / l, 0, x / l], -0.07), w[b].M), up = w[M.par[b]].M, T = A.mul(about([-z / l, 0, x / l], 0.07), w[b].M);
      const high = (m) => A.ap(m, A.ap([w[b].M[0], w[b].M[3], w[b].M[6], w[b].M[1], w[b].M[4], w[b].M[7], w[b].M[2], w[b].M[5], w[b].M[8]], tip.map((v, i) => v - w[b].t[i])))[1];
      o.r[f][b] = A.angles(A.mul([up[0], up[3], up[6], up[1], up[4], up[7], up[2], up[5], up[8]], high(R) < high(T) ? R : T), o.r[f][b]);
    }
  }
  return { ...o, sounds: c.sounds, tex: c.tex };
}
// He goes ahead in hops, `step` in each frame on average, but only while he is off the ground. With the step of Kunemon, who gives the
// other movements, he was left behind by a player who runs
function hop(M, c, step) {
  const o = fresh(c), up = [], far = -step * (c.N - 1);
  for (let f = 1; f < c.N; f++) up.push(Math.max(0, -3 - (lowest(M, A.world(M, c.r[f], c.l[f])) + lowest(M, A.world(M, c.r[f + 1], c.l[f + 1]))) / 2) > 0 ? 1 : 0);
  const all = up.reduce((a, b) => a + b, 0) || 1;
  let z = 0;
  for (let f = 1; f <= c.N; f++) { o.l[f][0] = [0, 0, Math.round(far * z / all)]; z += up[f - 1] || 0; }
  return o;
}

// The eye is half of the face, mirrored: 0 open, 1 closed, both of the disc; 2 tired and 3 stern are the open one under a lid of the color of the skin
const EYES = [{ piece: [64, 0, 64, 53], from: [[64, 156], [0, 156], [64, 156], [64, 156]], size: [64, 53] }];
const EYE = { left: 11, right: 47, top: 14, tired: [23, 33], stern: [30, 20] };     // as in the disc; the lid goes from the side of the mouth to the other
const LOOKS = {        // [frame, eye]
  0: [[1, 0], [17, 1], [19, 0]], 1: "tired", 3: "tired", 5: [[1, 0], [10, 1], [30, 0], [44, 1], [62, 0]], 7: [[1, 0], [8, 2], [46, 0]], 8: [[1, 0], [14, 1], [34, 0]], 9: [[1, 0], [10, 2], [24, 1]], 10: [[1, 2], [14, 1], [32, 0]],
  11: [[1, 0], [6, 1], [30, 0]], 12: [[1, 0], [5, 1], [12, 0]], 13: [[1, 0], [6, 1], [32, 0]], 14: "tired", 15: "tired", 16: [[1, 2], [12, 1], [16, 2]], 17: [[1, 2], [7, 1]], 18: "tired", 19: [[1, 2]],
  21: [[1, 1], [10, 0]], 22: [[1, 0], [7, 1], [15, 0]], 25: [[1, 2]], 27: [[1, 3], [10, 1], [14, 3]], 33: [[1, 3]], 34: "tired", 35: [[1, 2]], 36: [[1, 3]], 37: [[1, 1]], 40: [[1, 1], [26, 2], [34, 3]], 41: [[1, 1], [26, 2], [36, 3]],
  42: [[1, 0], [8, 1], [36, 0]], 43: [[1, 1], [6, 2], [16, 1]], 44: [[1, 1], [8, 2], [16, 3]]
};
function looks(T, [face, ...room], out) {
  const at = (x, y) => 544 + (y * 256 + x >> 1), get = (x, y) => T[at(x, y)] >> (x & 1) * 4 & 15, put = (x, y, c) => { const o = at(x, y), k = (x & 1) * 4; T[o] = T[o] & ~(15 << k) | c << k; };
  const [, , w, h] = face, k = w / 64, own = (x, y) => get(room[0][0] + x, room[0][1] + y);
  const skin = own(Math.round(30 * k), 2), ink = own(Math.round(27 * k), Math.round(33 * k));
  [[2, EYE.tired], [3, EYE.stern]].forEach(([v, [from, to]]) => {
    for (let x = Math.round(EYE.left * k); x <= Math.round(EYE.right * k); x++) {
      const line = Math.round((from + (to - from) * (x / k - EYE.left) / (EYE.right - EYE.left)) * k);
      for (let y = Math.round(EYE.top * k); y < line; y++) put(room[v][0] + x, room[v][1] + y, skin);
      // the lid only has a line where the eye is under it
      for (let y = line; y < line + 2; y++) if (own(x, y) !== skin) put(room[v][0] + x, room[v][1] + y, ink);
    }
  });
  const swap = (f, v) => ({ f, b: [room[v][1], room[v][0] / 4, h, w / 4, face[1], face[0] / 4] });
  for (const q in out) {
    const N = out[q].N, L = LOOKS[q] === "tired" ? [[1, 2], [Math.round(N * 0.45), 1], [Math.round(N * 0.65), 2]] : LOOKS[q] ?? (q < 46 ? [[1, 0]] : [[1, 3]]);
    out[q].tex = L.filter(([f]) => f <= N).map(([f, v]) => swap(f, v));
  }
}

export async function shape({ dw1, ra, dcb }) {
  const m = about(await ra.list.find((x) => x.name === "Wormmon").load()), id = (k) => m.clips.findIndex((c) => c.id === k);
  const TAKES = {       // [clip of Rumble Arena, frames here, [[frame here, frame there]...]]
    idle: [0, 21, [[1, 0], [21, 29]]], walk: [1, 10, [[1, 0], [10, 15]]], dash: [2, 13, [[1, 0], [13, 19]]], low: [19, 33, [[1, 0], [33, 30]]], dizzy: [15, 31, [[1, 0], [31, 29]]],
    guard: [21, 7, [[1, 0], [7, 10]]], thrown: [16, 11, [[1, 0], [11, 14]]], rise: [18, 13, [[1, 0], [13, 14]]], hops: [28, 30, [[1, 2], [30, 45]]], win: [28, 34, [[1, 40], [34, 89]]],
    butt: [5, 20, [[1, 0], [5, 3], [8, 6], [13, 9], [20, 12]]], whirl: [8, 28, [[1, 0], [9, 3], [20, 10], [28, 14]]], spit: [22, 30, [[1, 0], [7, 6], [12, 12], [20, 17], [30, 27]]], stare: [30, 32, [[1, 21], [12, 32], [15, 38], [22, 48], [32, 59]]]
  };
  const names = Object.keys(TAKES), r = convert(m, Object.fromEntries(names.map((k, i) => [i, { frames: cut(m, id(TAKES[k][0]), TAKES[k][1], TAKES[k][2]) }])), { scale: SCALE, spare: EYES });
  const M = A.load(r.mmd, r.sk), own = Object.fromEntries(names.map((k, i) => [k, M.clips[i]])), G = A.load(...await dw1.list.find((x) => x.num === KUNEMON).raw());
  const c = reorder(await dcb.list.find((x) => x.num === CARD.num).load(), CARD.order);
  const q = convert(c, { 0: { frames: cut(c, 0, 2, [[1, 0], [2, 1]]) }, 1: { frames: cut(c, 1, 84, [[1, 11], [80, 129.5], [84, 130]]) } }, { scale: CARD.scale }), D = A.load(q.mmd, q.sk);
  const { join } = fitter({ map: MAP, size: SIZE, tail: [], head: [], arms: [], legs: [], hisLoose: [] }), out = {};
  for (const k in G.clips) if (+k < 46) out[k] = settle(M, A.transfer(M, G, MAP, G.clips[k], SIZE));
  const guard = ref(own.idle, 1), meet = (x, inn = 3, end = 6) => join(M, x, guard, inn, end, false), loop = (x) => closed(M, settle(M, x));
  const walk = closed(M, settle(M, chain([own.walk, part(own.walk, 2)], 0))), run = closed(M, settle(M, own.dash, 0.45));
  Object.assign(out, {
    0: loop(own.idle), 33: loop(own.idle), 2: hop(M, walk, 20), 4: hop(M, run, 41), 11: meet(settle(M, own.hops, 0.7)), 34: loop(own.dizzy), 16: loop(own.dizzy),
    1: loop(own.low), 14: loop(own.low), 17: loop(own.low), 18: loop(own.low), 37: meet(settle(M, own.guard), 0, 0),
    40: meet(settle(M, chain([own.thrown, hold(own.thrown, 8), own.rise], 2), 0.5), 0, 4), 42: meet(settle(M, own.win, 0.35)),
    43: meet(settle(M, chain([own.thrown, hold(own.thrown, 12)], 0), 0.5), 3, 0), 44: meet(settle(M, own.rise), 0, 4),
    46: meet(settle(M, own.butt)), 47: meet(settle(M, own.spit)), 48: meet(settle(M, own.stare)), 49: meet(settle(M, own.whirl)),
    [FINISH]: meet(settle(M, A.transfer(M, D, CARD.map, D.clips[1], 1)), 4, 5)
  });
  const down = (a, b) => (f) => ease((f - a) / (b - a));
  out[9] = lie(M, out[9], out[9].N, down(27, 36));
  out[21] = lie(M, out[21], 1, (f) => 1 - down(4, 15)(f));
  out[40] = lie(M, out[40], 18, (f) => down(5, 9)(f) * (1 - down(20, 25)(f)));
  out[43] = lie(M, out[43], out[43].N, down(5, 9));
  out[44] = lie(M, out[44], 1, (f) => 1 - down(1, 6)(f));
  out[35] = fresh(out[2]); out[36] = fresh(out[4]);
  for (const k in out) {
    const his = G.clips[k], N = out[k].N;
    out[k].sounds = k < 46 && his ? his.sounds.map((t) => ({ ...t, f: Math.max(1, Math.round(A.place(his.N, N, t.f))) })) : k >= 46 ? [{ f: 4, s: 0x436 }, { f: RELEASE[k] - 1, s: 0x437 }] : [];
  }
  looks(r.tim, r.eye, out);
  return { M, r, out, G, D };
}

// Sticky Net: scripts 1033 and 2021 of the disc. The movement above starts at frame 22 of the first one, three of its frames in each of ours
const NET = { model: 149, cast: 1033, hit: 2021, from: 22, join: 250, strike: 9, last: 78, splash: 150, burst: 200, without: [1, 42], skip: [0, 1, 2, 3, 40, 41], stiff: true, both: true, front: 132, stay: 9, drop: 130, leaps: [[241, 259, 0, 0]] };
// what the script hangs from a bone (a number of the disc): at the place of the same one here, turned as the one of the disc
function bones(M, c, D, d) {
  return (s, bone) => { const his = CARD.order.indexOf(bone) + 1, mine = CARD.map.indexOf(his) + 1, f = Math.max(1, Math.min(c.N, Math.round((s - NET.from) / 3) + 1)); return { m: A.world(D, d.r[f], d.l[f])[his].M, pos: A.world(M, c.r[f], c.l[f])[mine].t.map((v) => v / CARD.scale) }; };
}

export async function build(discs, step) {
  const { M, r, out, D } = await shape(discs);
  step(0.7);
  return { "WORMMON.MMD": A.save(M, out), "WORMMON.TIM": picture(r.tim, bytes(FIGURES), bytes(PALETTE)), "WORMMON_skeleton.bin": r.sk, "icon.tim": bytes(ICON), "finisher.bin": await scene(discs.dcb, { ...NET, head: bones(M, out[FINISH], D, D.clips[1]) }), "digimon.txt": Uint8Array.from(TEXT, (c) => c.charCodeAt(0)) };
}
