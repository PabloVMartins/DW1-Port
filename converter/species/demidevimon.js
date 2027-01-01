// DemiDevimon: model, textures, eyes and most movements from Digimon World 2; the victory, two attacks and the finisher, with its
// syringes, from Digital Card Battle. What neither disc has is of Piximon, who also is a round body that flies with two wings.
// The clips of the discs are cut, timed, joined and brought to this body; written here are only the run (his walk, faster and leaning), the
// meal, and two things that his texture does not have: the eyes half closed and the mouth open, both made of its own pixels.
import { convert } from "../lib/own.js";
import { reorder, reroot } from "../lib/order.js";
import * as A from "../lib/anim.js";
import { cut, fitter, slerp } from "../lib/borrow.js";
import { picture, bytes, voice } from "../lib/soft.js";
import { scene } from "../lib/scene.js";
import { FIGURES, PALETTE, ICON, TEXT } from "./demidevimon_assets.js";

// bones: 1 body, 2-4 and 5-7 legs, 8 and 9 small wings, 10 and 11 wings, 12 and 13 horns; the first of each pair on the side of -x
const PARENTS = [-1, 0, 1, 2, 0, 4, 5, 0, 0, 0, 0, 0, 0], SCALE = 0.185;
const MAP = TEXT.match(/^map = (.*)$/m)[1].trim().split(/\s+/).map(Number);       // of Piximon
const PIXIMON = 55, SIZE = 0.9;
const CARD = { num: 147, scale: 0.86, map: [1, 2, 2, 3, 4, 4, 5, 12, 13, 6, 9, 14, 18] };      // the same bones in Digital Card Battle
const HOVER = 0.6;                              // how much of the height at which he flies in World 2
const WINGS = [8, 9, 10, 11], LOOSE = [...WINGS, 12, 13];
// frame on which the effect of each technique leaves, from the scripts of the disc
const RELEASE = { 46: 8, 47: 12, 48: 15, 49: 50 }, FINISH = 49, RISE = 0.35;      // he rises less than in the disc

const ref = (c, f) => ({ r: c.r[f], l: c.l[f] });
const fresh = (c) => ({ ...c, bytes: undefined, r: c.r.map((f) => f.map((x) => x.slice())), l: c.l.map((f) => f.map((x) => x.slice())), loops: c.loops.map((p) => ({ ...p })), sounds: [], tex: [] });
const lowest = (M, W, skip) => { let y = -1e9; for (let b = 1; b < M.n; b++) if (!skip.includes(b)) for (const p of M.V[b]) y = Math.max(y, A.ap(W[b].M, p)[1] + W[b].t[1]); return y; };
const ease = (k) => k <= 0 ? 0 : k >= 1 ? 1 : k * k * (3 - 2 * k);

// clips one after the other, each going into the next over `mix` frames
function chain(M, list, mix) {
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
// He flies lower than in World 2 (`high`: how much of the height is left), and nothing but the wings goes into the ground
function settle(M, c, high) {
  const o = fresh(c);
  for (let f = 1; f <= c.N; f++) { const y = lowest(M, A.world(M, c.r[f], c.l[f]), LOOSE); o.l[f][1][1] += Math.round((y < 0 ? y * high(f) : 0) - y); }
  return { ...o, sounds: c.sounds, tex: c.tex };
}
// The whole body leans ahead: degrees(frame)
function lean(M, c, degrees) {
  const o = fresh(c);
  for (let f = 1; f <= c.N; f++) { const a = degrees(f); if (a) o.r[f][1] = A.angles(A.mul(A.rot([a * 2048 / 180, 0, 0]), A.rot(c.r[f][1])), o.r[f - 1]?.[1] ?? c.r[f][1]); }
  return o;
}
const between = (keys) => (f) => { let i = 1; while (i < keys.length - 1 && keys[i][0] < f) i++; const [a, x] = keys[i - 1], [b, y] = keys[i]; return x + (y - x) * ease((f - a) / (b - a)); };
// the angle that each frame needs, without jumps from one to the next
const calm = (need, loop) => {
  const n = need.length, at = (L, i) => L[loop ? (i % (n - 1) + n - 1) % (n - 1) : Math.max(0, Math.min(n - 1, i))], near = [-3, -2, -1, 0, 1, 2, 3];
  const wide = need.map((_, i) => Math.max(...near.map((d) => at(need, i + d))));
  return wide.map((_, i) => near.reduce((t, d) => t + at(wide, i + d), 0) / near.length);
};
const points = (M, W, b) => M.V[b].map((p) => A.ap(W[b].M, p).map((x, i) => x + W[b].t[i]));
const LEGS = [[2, 3, 4], [5, 6, 7]];
// Each leg on its side: in the movements of Piximon, whose legs are thinner, one foot went into the other
function astride(M, c, room) {
  const o = fresh(c), side = (W) => { const T = A.tr(W[1].M), x = LEGS.map((L) => L.flatMap((b) => points(M, W, b)).map((p) => A.ap(T, p.map((v, i) => v - W[1].t[i]))[0])); return Math.max(...x[0]) - Math.min(...x[1]); };
  const open = (f, a, axis) => LEGS.map((L, i) => { const t = [0, 0, 0]; t[axis] = a * (i ? 1 : -1) * (axis === 2 ? -1 : 1) * 2048 / 180; return A.angles(A.mul(A.rot(t), A.rot(c.r[f][L[0]])), o.r[f - 1]?.[L[0]] ?? c.r[f][L[0]]); });
  const tries = [2, 1].map((axis) => Array.from({ length: c.N }, (_, j) => {
    for (let a = 0; a <= 60; a += 3) { const R = c.r[j + 1].map((x) => x.slice()), q = open(j + 1, a, axis); R[2] = q[0]; R[5] = q[1]; if (side(A.world(M, R, c.l[j + 1])) <= room) return a; }
    return 90;
  })), best = Math.max(...tries[0]) <= Math.max(...tries[1]) ? 0 : 1, need = calm(tries[best], c.loops.length);
  for (let f = 1; f <= c.N; f++) if (need[f - 1] > 0.1) [o.r[f][2], o.r[f][5]] = open(f, need[f - 1], best ? 1 : 2);
  return o;
}
// wings and horns stay above the ground: each one turns up, around the line from his back to his face
function above(M, c) {
  const o = fresh(c);
  for (const b of LOOSE) {
    const up = (f, a) => { const P = A.world(M, c.r[f], c.l[f])[1].M, t = A.rot([0, 0, a * 2048 / 180]); return A.angles(A.mul(A.tr(P), A.mul(t, A.mul(P, A.rot(c.r[f][b])))), o.r[f - 1]?.[b] ?? c.r[f][b]); };
    const tries = [1, -1].map((way) => Array.from({ length: c.N }, (_, j) => {
      const R = c.r[j + 1].map((x) => x.slice());
      for (let a = 0; a <= 120; a += 4) { if (a) R[b] = up(j + 1, a * way); if (Math.max(...points(M, A.world(M, R, c.l[j + 1]), b).map((p) => p[1])) <= 0) return a; }
      return 180;
    })), way = Math.max(...tries[0]) <= Math.max(...tries[1]) ? 1 : -1, need = calm(tries[way > 0 ? 0 : 1], c.loops.length);
    for (let f = 1; f <= c.N; f++) if (need[f - 1] > 0.1) o.r[f][b] = up(f, need[f - 1] * way);
  }
  return o;
}
const closed = (M, c) => { const o = fresh(c); for (let b = 1; b < M.n; b++) { o.r[c.N][b] = o.r[1][b].slice(); o.l[c.N][b] = o.l[1][b].slice(); } o.loops = [{ s: 1, e: c.N, c: 255 }]; return o; };
// the way ahead: as much for each frame as the lender
const ahead = (c, his) => { const o = fresh(c), v = his.l[his.N][0][2] / (his.N - 1); for (let f = 1; f <= c.N; f++) o.l[f][0] = [0, 0, Math.round(v * (f - 1))]; return o; };

// The sound of the wings, the one of Piximon: each time they start to go down
const FLAP = 0x10f, LEAST = 120;
function beats(M, c) {
  const tip = M.V[10].reduce((a, p) => Math.hypot(...p) > Math.hypot(...a) ? p : a), y = [0], out = [];
  for (let f = 1; f <= c.N; f++) { const W = A.world(M, c.r[f], c.l[f]); y[f] = A.ap(W[10].M, tip)[1] + W[10].t[1] - W[1].t[1]; }
  for (let f = 2, top = 1, low = 0; f <= c.N; f++) {       // `low` is 0 while they go up
    if (!low && y[f] < y[top]) top = f;
    else if (!low && y[f] - y[top] >= LEAST) { out.push({ f: top, s: FLAP }); low = f; }
    else if (low && y[f] > y[low]) low = f;
    else if (low && y[low] - y[f] >= LEAST) { top = f; low = 0; }
  }
  return out;
}

// The eyes: 0 open, 1 wide open, 2 closed, as in the disc, 3 half closed. They are 16x16 and two, each in its own piece of the face. The
// mouth is half of it, as the texture is mirrored in the middle: 0 as it is, 1 open to chew, 2 wide,
// 3 closed and sad
const EYES = [{ piece: [0, 0, 40, 40], from: [[80, 0], [96, 0], [112, 0], [112, 0]], size: [16, 16] }, { piece: [40, 0, 40, 40], from: [[80, 16], [96, 16], [112, 16], [112, 16]], size: [16, 16] },
  { piece: [48, 64, 24, 48], from: [[48, 68], [48, 68], [48, 68], [48, 68]], size: [24, 36] }];
const BITES = [15, 38], MEAL = [[1, 0], [5, 1], [8, 2], [BITES[0], 0], [19, 1], [22, 0], [25, 1], [28, 0], [30, 1], [32, 2], [BITES[1], 0], [42, 1], [45, 0], [48, 1], [51, 0]];
// his own movements, where the legs are as they have to be
const CLEAN = [0, 2, 3, 4, 5, 8, 9, 11, 12, 21, 33, 35, 36, 37, 40, 42, 43, 44];
const LOOKS = {        // [frame, eyes]
  0: [[1, 0], [17, 2], [19, 0]], 1: "tired", 3: "tired", 5: [[1, 0], [8, 2], [22, 0]], 7: [[1, 0], [10, 2], [60, 0]], 8: [[1, 0], [6, 1], [BITES[0], 2], [19, 0], [31, 1], [BITES[1], 2], [51, 0]], 9: [[1, 0], [9, 2], [13, 0], [21, 2]], 10: [[1, 0], [12, 1], [20, 2], [45, 0]],
  11: [[1, 0], [6, 2], [16, 0], [26, 2], [34, 0]], 12: [[1, 1], [14, 0]], 13: [[1, 0], [6, 2], [30, 0]], 14: "tired", 15: "tired", 16: [[1, 1], [9, 0], [12, 1]], 17: [[1, 2], [6, 0], [8, 2], [17, 0], [19, 2]],
  18: "tired", 19: [[1, 0], [9, 2], [26, 0]], 21: [[1, 2], [12, 0]], 22: [[1, 0], [9, 2], [18, 0]], 25: [[1, 0], [10, 2], [22, 0]], 27: [[1, 2], [6, 0], [12, 2]], 34: "tired", 37: [[1, 2]],
  40: [[1, 1], [5, 2], [30, 0]], 41: [[1, 1], [6, 2], [22, 0]], 42: [[1, 0], [14, 2], [40, 0]], 43: [[1, 1], [6, 2]], 44: [[1, 2], [12, 0]]
};
// the lid of the closed eye over the upper half of the open one, lower on the outer side; the mouth opens under the line of the teeth, and what is below goes down
const LID = (x) => 7 + Math.round((x - 2) / 3), TEETH = [19, 19, 19, 19, 19, 19, 18, 18, 17, 17, 16, 15, 14, 14], OPEN = [0, 6, 14], LIP = 4, TALL = 36;
function draw(T, eye) {
  const at = (x, y) => 544 + (y * 256 + x >> 1), get = (x, y) => T[at(x, y)] >> (x & 1) * 4 & 15, put = (x, y, c) => { const o = at(x, y), k = (x & 1) * 4; T[o] = T[o] & ~(15 << k) | c << k; };
  for (const i of [0, 1]) {
    const [open, , shut, half] = eye.slice(i * 5 + 1, i * 5 + 5);
    for (let y = 0; y < 16; y++) for (let x = 0; x < 16; x++) put(half[0] + x, half[1] + y, get((y < LID(x) ? shut : open)[0] + x, (y < LID(x) ? shut : open)[1] + y));
    for (let x = 2; x < 14; x++) put(half[0] + x, half[1] + LID(x), get(shut[0] + 8, shut[1] + 10));
  }
  const [own, ...room] = eye.slice(10), ink = get(own[0] + 3, own[1] + 19);
  OPEN.forEach((deep, v) => { if (deep) for (let x = 0; x < TEETH.length; x++) {
    const d = Math.round(deep * Math.sqrt(1 - (x / TEETH.length) ** 2));
    for (let y = LIP; y < LIP + TALL; y++) put(room[v][0] + x, room[v][1] + y - LIP, y <= TEETH[x] || !d ? get(own[0] + x, own[1] + y) : y <= TEETH[x] + d ? ink : get(own[0] + x, own[1] + Math.max(y - d, y > 36 ? y : 0)));
  } });
  // the teeth behind the lip, whose line goes down at the corner
  const sad = room[3], lip = get(own[0] + 10, own[1] + 28);
  for (let x = 0; x < 20; x++) for (let y = 7; y < 21; y++) { const line = 12 + Math.round(5 * (x / 18) ** 2); if (x < 18 || get(own[0] + x, own[1] + y) !== ink) put(sad[0] + x, sad[1] + y - LIP, x < 19 && y === line ? ink : lip); }
}
function looks(out, eye) {
  const swap = (f, v) => [0, 1].map((i) => { const [x, y] = eye[i * 5], [a, b] = eye[i * 5 + 1 + v]; return { f, b: [b, a / 4, 16, 4, y + 16, (x + 16) / 4] }; });
  const mouth = (f, v) => { const [x, y] = eye[10], [a, b] = eye[11 + v]; return { f, b: [b, a / 4, TALL, 6, y + LIP, x / 4] }; };
  for (const k in out) {
    const N = out[k].N, L = LOOKS[k] === "tired" ? [[1, 3], [Math.round(N * 0.45), 2], [Math.round(N * 0.65), 3]] : LOOKS[k] ?? (k < 46 ? [[1, 0]] : [[1, 0], [RELEASE[k] ?? 40, 1], [(RELEASE[k] ?? 40) + 7, 0]]);
    out[k].tex = L.filter(([f]) => f <= N).flatMap(([f, v]) => swap(f, v));
    out[k].tex = [...out[k].tex, ...(+k === 8 ? MEAL : [[1, LOOKS[k] === "tired" ? 3 : 0]]).map(([f, v]) => mouth(f, v))].sort((a, b) => a.f - b.f);
  }
}

export async function shape({ dw1, dw2, dcb }) {
  const w = reroot(await dw2.list.find((x) => x.num === 217).load(), PARENTS.map((_, i) => i), PARENTS), id = (k) => w.clips.findIndex((c) => c.id === k);
  const TAKES = {       // [clip of World 2, frames here, [[frame here, frame there]...]]
    idle: [0, 41, [[1, 0], [41, 60]]], walk: [31, 17, [[1, 0], [17, 31]]], tired: [30, 21, [[1, 0], [21, 31]]],  run: [31, 12, [[1, 0], [12, 31]]],
    hurt: [10, 17, [[1, 0], [17, 23]]], drop: [20, 24, [[1, 0], [14, 3], [24, 8]]], fall: [21, 9, [[1, 0], [9, 12]]], bounce: [22, 12, [[1, 0], [12, 17]]], rise: [90, 21, [[1, 0], [21, 29]]], down: [100, 30, [[1, 0], [30, 44]]],
    joy: [80, 40, [[1, 0], [40, 58]]], hop: [80, 33, [[1, 0], [33, 30]]],
    kick: [70, 22, [[1, 36], [8, 46], [14, 54], [22, 60]]], sting: [50, 24, [[1, 30], [12, 46], [18, 54], [24, 60]]], beat: [60, 32, [[1, 12], [15, 46], [22, 54], [32, 60]]]
  };
  const names = Object.keys(TAKES), r = convert(w, Object.fromEntries(names.map((k, i) => [i, { frames: cut(w, id(TAKES[k][0]), TAKES[k][1], TAKES[k][2]) }])), { scale: SCALE, spare: EYES });
  const M = A.load(r.mmd, r.sk), own = Object.fromEntries(names.map((k, i) => [k, M.clips[i]])), P = await dw1.list.find((x) => x.num === PIXIMON).raw(), G = A.load(...P);
  // Digital Card Battle: the same Digimon with another skeleton
  const c = await dcb.list.find((x) => x.num === CARD.num).load(), whole = (i, N, keys) => ({ frames: cut(c, i, N, keys) });
  const q = convert(c, { 0: whole(0, 2, [[1, 0], [2, 1]]), 1: whole(6, 80, [[1, 0], [80, 120]]), 3: whole(1, 78, [[1, 31], [59, 118], [78, 118]]), 4: whole(7, 10, [[1, 17], [10, 24]]) }, { scale: CARD.scale }), D = A.load(q.mmd, q.sk);
  const card = (i) => A.transfer(M, D, CARD.map, D.clips[i], 1), his = (k) => A.transfer(M, G, MAP, G.clips[k], SIZE);
  const { join } = fitter({ map: MAP, size: SIZE, tail: [], head: [], arms: [], legs: [], hisLoose: [] }), out = {};
  for (const k in G.clips) if (+k < 46) out[k] = his(k);
  const guard = ref(own.idle, 1), meet = (x, inn = 3, end = 6) => join(M, x, guard, inn, end, false);
  Object.assign(out, {
    0: closed(M, own.idle), 33: closed(M, own.idle), 2: ahead(closed(M, own.walk), G.clips[2]), 3: ahead(lean(M, closed(M, own.tired), () => 14), G.clips[3]), 4: ahead(lean(M, closed(M, own.run), () => 24), G.clips[4]),
    5: meet(own.hop), 9: chain(M, [{ ...own.idle, N: 8 }, own.drop], 8), 11: meet(own.joy), 12: meet(own.hurt, 0), 21: meet(own.rise, 0, 4),
    37: meet(card(4), 0, 4), 40: meet(chain(M, [own.fall, own.bounce, own.rise], 2), 0, 4), 42: meet(card(1), 3, 14), 43: chain(M, [own.fall, own.down], 3), 44: meet(own.rise, 0, 4),
    46: meet(own.kick), 47: meet(own.sting), 48: meet(own.beat), [FINISH]: meet(card(3), 4, 18)
  });
  // he leans back with the mouth open, comes down on the food and chews, twice; the wings go on
  out[8] = lean(M, chain(M, [{ ...own.idle, N: 40 }, { ...own.idle, N: 16 }], 0), between([[1, 0], [10, -14], [BITES[0], 26], [19, 6], [22, 12], [25, 6], [28, 10], [33, -14], [BITES[1], 26], [42, 6], [45, 12], [48, 6], [51, 10], [56, 0]]));
  const span = (c) => { const W = A.world(M, c.r[1], c.l[1]), T = A.tr(W[1].M), x = LEGS.map((L) => L.flatMap((b) => points(M, W, b)).map((p) => A.ap(T, p.map((v, i) => v - W[1].t[i]))[0])); return Math.max(...x[0]) - Math.min(...x[1]); }, room = span(own.idle);
  for (const k in out) if (+k < 46 && !CLEAN.includes(+k)) out[k] = astride(M, out[k], room);
  out[35] = fresh(out[2]); out[36] = fresh(out[4]);
  const high = (c) => c.l[RELEASE[FINISH]][1][1], disc = high(settle(M, out[FINISH], () => 1));
  for (const k in out) { out[k] = settle(M, out[k], k === "9" ? (f) => HOVER * (1 - ease((f - 6) / 18)) : () => HOVER); if (+k === FINISH) { const low = (f) => lowest(M, A.world(M, out[k].r[f], out[k].l[f]), LOOSE), from = low(1); for (let f = 2; f <= out[k].N; f++) out[k].l[f][1][1] -= Math.round((low(f) - from) * (1 - RISE / HOVER)); } out[k] = above(M, out[k]); out[k].sounds = [...G.clips[k < 46 ? k : 0].sounds.filter((t) => k < 46 && t.s !== FLAP && t.s !== 0x10b).map((t) => ({ ...t, f: Math.max(1, Math.round(A.place(G.clips[k].N, out[k].N, t.f))) })), ...beats(M, out[k])].sort((a, b) => a.f - b.f); }
  out[8].sounds = [...out[8].sounds.filter((t) => t.s === FLAP), ...BITES.map((f) => ({ f, s: 0x100 }))].sort((a, b) => a.f - b.f);
  out[25].sounds = [...out[25].sounds, { f: 5, s: 0x332 }].sort((a, b) => a.f - b.f);      // scolded after refusing: the cry of the other scolding
  for (const k in RELEASE) out[k].sounds = [...out[k].sounds, { f: 4, s: 0x436 }, { f: RELEASE[k] - 1, s: 0x437 }].sort((a, b) => a.f - b.f);
  draw(r.tim, r.eye); looks(out, r.eye);
  return { M, r, out, lower: Math.round((high(out[FINISH]) - disc) / CARD.scale) };
}

// Demi Dart: scripts 1027 and 2029 of the disc. The syringes leave on our frame 50 and strike on 59 (`EFFECTS` in finishers.c): three frames
// of the script in each of ours
const DART = { model: 147, cast: 1027, hit: 2029, from: 62, join: 212, strike: 24, last: 62, splash: 0, burst: 0, stiff: true, late: true, leaping: [1, 2, 3, 4], trails: [5, 6, 7, 8], skip: [0, 1, 2, 3, 4, 5, 6, 7],
  leaps: [[210, 236, -80, -60], [210, 236, 80, -60], [210, 245, -80, 60], [210, 245, 80, 60]] };
function body(M, c) {
  return (s) => { const f = Math.max(1, Math.min(c.N, (s - DART.from) / 3 + 1)), a = Math.floor(f), b = Math.min(c.N, a + 1), [p, q] = [a, b].map((i) => A.world(M, c.r[i], c.l[i])[1]); return { m: p.M, pos: p.t.map((v, i) => (v + (q.t[i] - v) * (f - a)) / CARD.scale) }; };
}

// The voice is the one of Piximon: in battle by `voice`; the one outside is the set 0 of the disc, which the game takes for none
export async function build(discs, step) {
  const { M, r, out, lower } = await shape(discs);
  step(0.7);
  return { "DEMIDEVIMON.MMD": A.save(M, out), "DEMIDEVIMON.TIM": picture(r.tim, bytes(FIGURES), bytes(PALETTE)), "DEMIDEVIMON_skeleton.bin": r.sk, "DEMIDEVIMON_daily.VHB": await voice(discs.dw1.disc), "icon.tim": bytes(ICON), "finisher.bin": await scene(discs.dcb, { ...DART, lower, head: body(M, out[FINISH]) }), "digimon.txt": Uint8Array.from(TEXT, (c) => c.charCodeAt(0)) };
}
