// Leafmon: a body of our own, with a pacifier and a tail that ends in a leaf over its head. The jumps, the stretching and the sounds
// are the ones of Botamon, from the disc of Digimon World; it sleeps and faints under its leaf.
import * as A from "../lib/anim.js";
import { file, sizes, world, level, swing, faces, pose, melt, unpack, bytes, voice, picture } from "../lib/soft.js";
import { normals, tmd, resize, skin, tube, mirror } from "../lib/mold.js";
import { TEXTURE, FIGURES, PALETTE, ICON } from "./leafmon_assets.js";
import { EGG } from "./leafmon_egg.js";

const SIZE = 0.92;      // of Botamon
const BOTAMON = 1, FLOOR = 44, TOP = -46, TURN = 125, TALL = 95 / (FLOOR - TOP), WIDE = 58, DEEP = 55;
// bones: 1 and 2 body, as in Botamon; 3 and 4 tail, 5 leaf, 6 pacifier, 7 right ear (+x), 8 left ear
const TAIL = [3, 4, 5], PACIFIER = 6, EARS = [7, 8], N = 9;
const PARENT = [1, 2, 3, 4, 2, 2, 2].slice(1), AT = [[0, 20, 40], [0, -38, 46], [0, -66, -14], [0, 10, -60], [27, -32, 2], [-27, -32, 2]];
const EYES = [0, 1, 2, 3, 4, 5].map((i) => "60" + (i * 9).toString(16).padStart(2, "0") + "1c091f03"), MOUTHS = [0, 1, 2, 3].map((i) => "00" + (48 + i * 4).toString(16) + "2c032600");
// eyes and mouth of Botamon (place in his texture) -> ours: open, drooping, closed, happy, angry, wide; pacifier, small, wide, closed without it
const EYE = { 0x2a: 0, 0x0c: 4, 0x12: 1, 0x18: 1, 0x1e: 2, 0x24: 2 }, MOUTH = { 0x0c: 0, 0x12: 1, 0x18: 1, 0x1e: 2 };
const HAPPY = [5, 11, 42], ANGRY = [33, 35, 36, 37, 46], STEPS = [2, 3, 4, 27, 35, 36];

// The tail in each movement, in degrees: [frame, whole tail forward, upper half forward, leaf forward, ears down]
const REST = [0, 0, 0, 0], LOW = [-4, 4, 9, 24], COVER = [2, 6, 10, 30], UP = [-10, -8, -12, -14];
const still = (p) => [[1, ...p]];
const wave = (from, to, beat) => { const L = [[1, ...REST]]; for (let f = from, k = 0; f < to; f += beat, k++) L.push([f, ...k % 2 ? [6, 4, 8, 8] : UP]); return [...L, [to, ...REST]]; };
const POSES = (k, n) => ({
  1: still(LOW), 3: still(LOW), 14: still(LOW), 15: still(LOW), 16: still(LOW), 17: still(LOW), 18: still(LOW), 34: still(LOW),
  5: wave(5, n, 6), 11: wave(6, n, 7), 42: wave(6, n, 7), 22: wave(6, n, 8),
  7: [[1, ...REST], [6, ...LOW], [n - 5, ...LOW], [n, ...REST]], 19: [[1, ...REST], [8, ...LOW], [n - 5, ...LOW], [n, ...REST]], 25: [[1, ...REST], [8, ...LOW], [n - 5, ...LOW], [n, ...REST]],
  9: [[1, ...REST], [12, ...UP], [n - 8, ...COVER]], 21: [[1, ...COVER], [16, ...UP], [n, ...REST]],
  12: [[1, ...REST], [4, -16, -12, -22, -20], [14, -12, -8, -14, -16], [n, ...REST]],
  13: [[1, ...REST], [6, ...LOW], [n - 6, ...LOW], [n, ...REST]],
  37: [[1, 2, 6, 14, 34], [n - 3, 2, 6, 14, 34], [n, ...REST]],      // it hides under the leaf
  43: [[1, ...REST], [6, ...UP], [n, ...COVER]], 44: [[1, ...COVER], [Math.round(n / 2), ...UP], [n, ...REST]],
})[k] || still(REST);

function body() {
  const rows = [[-47, 0], [-40, 0.5], [-20, 0.87], [6, 1.03], [30, 0.88], [44, 0.48], [44, 0]];
  return skin(rows.map(([y, w]) => Array.from({ length: 12 }, (_, j) => { const a = Math.PI * 2 * j / 12; return [WIDE * w * Math.sin(a), y, -DEEP * w * Math.cos(a)]; })));
}
const ball = (r) => skin([0, 1, 2, 3, 4].map((i) => Array.from({ length: 6 }, (_, j) => { const a = Math.PI * i / 4, b = Math.PI * 2 * j / 6; return [r * Math.sin(a) * Math.sin(b), -r * Math.cos(a), -r * Math.sin(a) * Math.cos(b)]; })));
const ear = () => tube([[-3, 6, 0, 11], [3, -6, 0, 12.5], [13, -19, 2, 8.5], [26, -34, 4, 0.1]], 0.7, 4);
// the two pieces of the stalk are round at both ends, so that no hole shows when it bends
function stalk(a, c, b, r) {
  const at = (t) => [0, 1, 2].map((j) => a[j] * (1 - t) ** 2 + 2 * c[j] * t * (1 - t) + b[j] * t * t), L = [[-0.14, 0.05], [0, 1.1], [0.5, 1.1], [1, 1.1], [1.14, 0.05]];
  return tube(L.map(([t, w]) => [...at(t), w * (r[0] + (r[1] - r[0]) * Math.max(0, Math.min(1, t)))]), 1, 5, [1, 0, 0]);
}
// The leaf, seen from its stalk: two halves that bulge on the sides of the rib, two lobes behind and a tip in front that hangs
function leaf() {
  const R = 5, C = 4, at = (s, t, under) => {
    const q = Math.abs(t), g = Math.min(1, 0.74 + 1.3 * s) * (1 - s ** 2.1) ** 0.85, back = 24 + 34 * Math.sin(Math.PI * Math.min(1, q * 1.08)) ** 0.8, edge = Math.max(q ** 2.4, s ** 8, (1 - s) ** 14);
    return [70 * t * g, -12 + 32 * q ** 2.2 * g + 48 * s ** 2.4 + 20 * (1 - s) ** 4 * q + 8 * Math.exp(-((t / 0.17) ** 2)) * (1 - s * 0.5) + (under ? 6 * (1 - edge) : 0), back + (-138 - back) * s];
  };
  const make = (under) => {
    const V = [], P = [], T = [];
    for (let i = 0; i <= R; i++) for (let j = 0; j <= C; j++) { V.push(at(i / R, j / C * 2 - 1, under)); P.push([i / R, j / C * 2 - 1]); }
    for (let i = 0; i < R; i++) for (let j = 0; j < C; j++) { const a = i * (C + 1) + j, b = a + 1, c = a + C + 1, d = c + 1; T.push(...[[a, c, b], [b, c, d]].map((t) => under ? t : [t[0], t[2], t[1]])); }
    const S = { V, T };
    return { ...S, N: normals(S), uv: (_, n, i) => [Math.round(159.5 + 31 * P[i][1]), Math.round((under ? 48 : 0) + 1 + 45 * P[i][0])] };
  };
  return [make(false), make(true)];
}
const around = ([x, y, z]) => [Math.round(Math.atan2(Math.abs(x), -z * WIDE / DEEP) / Math.PI * TURN), Math.max(0, Math.min(95, Math.round((y - TOP) * TALL)))];
const part = (S, uv) => [{ ...S, N: normals(S), uv }], clamp = (x) => Math.max(0, Math.min(1, x));

function tail(M, c, k) {
  const calm = STEPS.includes(k), deg = 2048 / 180, keys = POSES(k, c.N);
  swing(M, c, TAIL, calm ? { gain: 0.0007, most: 0.04, sway: 0.01 } : { gain: 0.0012, most: 0.07, sway: 0.015 });
  EARS.forEach((b, i) => swing(M, c, [b], { gain: 0.002, most: 0.1, sway: 0.03, side: i ? -1 : 1 }));
  for (let f = 1; f <= c.N; f++) {
    // a leaf does not stretch: most of what the body does is taken away again
    c.s[f][TAIL[0]] = [0, 1, 2].map((j) => Math.round(4096 * (4096 * 4096 / (c.s[f][1][j] * c.s[f][2][j])) ** 0.8));
    const [a, b, d, e] = pose(keys, f, 4);
    [a, b, d].forEach((x, i) => { c.r[f][TAIL[i]][0] += Math.round(x * deg); });
    EARS.forEach((q, i) => { c.r[f][q][2] += Math.round((i ? -e : e) * deg); });
  }
  clear(M, c);
  for (const p of c.loops) if (p.e <= c.N) for (const b of [...TAIL, ...EARS]) c.r[p.e][b] = c.r[p.s][b].slice();
}
// The leaf goes through neither the body nor the ground, and does not cover the face. Each frame tries the tail at some angles, and the
// way through all the frames that bends it least and changes least from one to the next is the one that stays
const TRIES = Array.from({ length: 23 }, (_, i) => i - 11), BEND = 100;
function clear(M, c) {
  const some = M.V[TAIL[2]].slice(), tail = TAIL[0], ap = (w, v) => [0, 3, 6].map((i, j) => w.M[i] * v[0] + w.M[i + 1] * v[1] + w.M[i + 2] * v[2] + w.t[j]);
  const fault = (f, q) => {
    const r = c.r[f].map((x, b) => b === tail ? [x[0] + q * BEND, x[1], x[2]] : x), W = world(M, r, c.l[f], c.s[f]), own = world(M, r.map((x, b) => b < 3 ? [0, 0, 0] : x), c.l[f].map((x, b) => b < 3 ? [0, 0, 0] : x), c.s[f].map((x, b) => b < 3 ? [4096, 4096, 4096] : x));
    let bad = 0;
    for (const v of some) {
      const [x, y, z] = ap(own[TAIL[2]], v), h = Math.hypot(x / WIDE, y / 47, z / DEEP);
      bad = Math.max(bad, ap(W[TAIL[2]], v)[1] - 2, (1.03 - h) * 50, Math.min(-48 - z, y + 26));
    }
    return bad;
  };
  const first = c.r.map((_, f) => f && fault(f, 0));
  if (!first.some((x) => x > 1)) return;
  let cost = [], from = [];
  for (let f = 1; f <= c.N; f++) {
    const now = TRIES.map((q) => Math.max(0, fault(f, q) - 1) * 6 + q * q * 0.4), way = [];
    cost = now.map((x, i) => {
      if (f === 1) return x;
      let best = 1e9;
      cost.forEach((y, j) => { const v = y + (i - j) ** 2 * 3; if (v < best) { best = v; way[i] = j; } });
      return x + best;
    });
    from[f] = way;
  }
  const at = [];
  let i = cost.indexOf(Math.min(...cost));
  for (let f = c.N; f >= 1; f--) { at[f] = TRIES[i]; i = from[f][i]; }
  for (let f = 1; f <= c.N; f++) c.r[f][tail][0] += Math.round(BEND * (at[Math.max(1, f - 1)] + 2 * at[f] + at[Math.min(c.N, f + 1)]) / 4);
  // upside down there is no such angle: the body rolls over its leaf
  const only = { ...M, V: M.V.map((v, b) => TAIL.includes(b) ? v : []) }, deep = c.r.map((r, f) => r && Math.max(0, A.low(only, world(M, r, c.l[f], c.s[f])) - 3)), near = [-4, -3, -2, -1, 0, 1, 2, 3, 4];
  for (let f = 1; f <= c.N; f++) c.l[f][1][1] -= Math.round(Math.max(...near.map((d) => (deep[f + d] || 0) * (1 - Math.abs(d) / 5))));
}
// The pacifier only leaves the mouth to eat: it goes in at the beginning and comes back in the next movement. Returns the mouths, which
// without it are closed in place of its ring
const EAT = 8, GONE = 4;
function suck(c, k, mouths) {
  if (k !== EAT) return [[1, 0]];
  for (let f = 1; f <= c.N; f++) {
    const s = Math.max(40, Math.round(4096 * (f < GONE ? 1 - f / GONE : 0)));
    c.l[f][PACIFIER] = [AT[3][0], AT[3][1], Math.round(AT[3][2] + 45 * (1 - s / 4096))]; c.s[f][PACIFIER] = [s, s, s];
  }
  const now = mouths.filter((m) => m[0] <= GONE).at(-1)[1], shut = (m) => m === 0 ? 3 : m;
  return [[1, 0], [GONE, shut(now)], ...mouths.filter((m) => m[0] > GONE).map(([f, m]) => [f, shut(m)])];
}

export async function build({ dw1 }, step) {
  const [mmd, bones] = await dw1.list.find((x) => x.num === BOTAMON).raw(), G = sizes(A.load(mmd, bones)), out = {};
  const e = ear(), skinned = ([x, y]) => [200, Math.round(46 + 46 * clamp((y + 33) / 41))], green = (from) => (p, n, i) => [Math.round(218 + 6 * n[0]), Math.round(46 + 46 * (from + 0.5 * clamp(Math.floor(i / 5) / 4)))];
  const pieces = [part(body(), around), part(stalk([0, 0, 0], [0, 0, 40], [0, -38, 46], [12, 9.5]), green(0)), part(stalk([0, 0, 0], [0, -44, 6], [0, -66, -14], [9.5, 7]), green(0.5)), leaf(),
    part(ball(15.5), ([x, y]) => [Math.round(240 + x * 0.8), Math.round(70 + y * 1.4)]), part(e, skinned), part(mirror(e), skinned)];
  const sk = Uint8Array.from([255, 255, 255, 0, 0, 1, ...PARENT.flatMap((p, i) => [1 + i, p])]), whole = [4096, 4096, 4096];
  const copy = (g, f) => ({ r: [...g.r[f].slice(0, 3).map((x) => x.slice()), ...AT.map(() => [0, 0, 0])], l: [...g.l[f].slice(0, 3).map((x) => x.slice()), ...AT.map((x) => x.slice())], s: [...g.s[f].slice(0, 3).map((x) => x.slice()), ...AT.map(() => whole.slice())] });
  const start = { N: 1, r: [], l: [], s: [], loops: [], sounds: [], tex: [] }, one = copy(G.clips[0], 1);
  for (const k of "rls") start[k][1] = one[k];
  const M = A.load(file(tmd(pieces), { 0: start }, N), sk), low = (D, c, f) => A.low({ ...D, n: 3 }, world(D, c.r[f], c.l[f], c.s[f])), floor = low(G, G.clips[0], 1);
  step(0.5);
  for (const k of Object.keys(G.clips).map(Number)) {
    const g = G.clips[k], c = { N: g.N, r: [], l: [], s: [], loops: g.loops, sounds: g.sounds }, want = [], now = [];
    for (let f = 1; f <= g.N; f++) {
      const x = copy(g, f);
      for (const q of "rls") c[q][f] = x[q];
      want.push(Math.min(2, low(G, g, f) - floor)); now.push(low(M, c, f));
    }
    let eyes = g.tex.filter((t) => t.b[0] === 0).map((t) => [t.f, EYE[t.b[1]]]), mouths = g.tex.filter((t) => t.b[0] === 16).map((t) => [t.f, MOUTH[t.b[1]]]);
    if (k === 0) eyes = [[1, 0], [19, 2], [21, 0]];
    if (HAPPY.includes(k)) eyes = eyes.map(([f, e]) => [f, e === 2 ? 3 : e]);
    if (ANGRY.includes(k)) eyes = eyes.map(([f, e]) => [f, e === 0 ? 4 : e]);
    if (k === 12) eyes = [[1, 5], [28, 0]];
    if (k === 13 || k === 7) eyes = [[1, 4], [c.N - 3, 0]];
    if (k === 9) {      // a yawn, and then it sits down and sleeps
      melt(c, FLOOR, [[1, 1, 1], [8, 1.06, 0.92], [18, 0.88, 1.18], [26, 0.9, 1.14], [38, 1.14, 0.8], [44, 1.1, 0.85], [c.N, 1.16, 0.78]]);
      eyes = [[1, 0], [6, 1], [12, 2]];
    } else if (k === 21) {
      melt(c, FLOOR, [[1, 1.16, 0.78], [8, 1.18, 0.76], [16, 0.9, 1.14], [22, 1.05, 0.95], [c.N, 1, 1]]);
      eyes = [[1, 2], [12, 1], [18, 0]];
    } else if (k === 43) {      // it staggers and sinks
      melt(c, FLOOR, [[1, 1, 1], [5, 0.88, 1.16], [11, 1.2, 0.72], [15, 1.12, 0.82], [22, 1.32, 0.56], [c.N, 1.34, 0.54]]);
      eyes = [[1, 5], [7, 1], [13, 2]];
    } else if (k === 44) {
      melt(c, FLOOR, [[1, 1.34, 0.54], [8, 1.34, 0.54], [18, 1.15, 0.78], [26, 0.88, 1.18], [32, 1.06, 0.94], [c.N, 1, 1]]);
      eyes = [[1, 2], [12, 1], [24, 0]];
    } else level(want, now, c.loops).forEach((y, i) => { c.l[i + 1][1][1] += y; });
    tail(M, c, k);
    if (!eyes.length || eyes[0][0] > 1) eyes.unshift([1, 0]);
    if (!mouths.length || mouths[0][0] > 1) mouths.unshift([1, 0]);
    out[k] = faces(c, eyes, suck(c, k, mouths), EYES, MOUTHS);
  }
  return { "LEAFMON.MMD": file(tmd(pieces, SIZE), resize(out, SIZE, STEPS), N), "LEAFMON.TIM": picture(unpack(TEXTURE), bytes(FIGURES), bytes(PALETTE)), "LEAFMON_skeleton.bin": sk, "LEAFMON_daily.VHB": await voice(dw1.disc), "icon.tim": bytes(ICON), "egg.tim": unpack(EGG), "digimon.txt": Uint8Array.from(TEXT, (c) => c.charCodeAt(0)) };
}
const TEXT = `# Leafmon, a model of our own with the movements and the sounds of Botamon
name = Leafmon
body = 1
care = 1
type = 1
level = 1
to = 197
bubble = 2 0 -160 0
mouth = 2 0 10 -66
loose = 3 8
# lime egg with darker zigzags, drawn in egg.tim; these colors are for a disc egg, when that file is missing
egg = 0 0xA5FA19 0x8CDC1E 0x78BE1E 0x64AA23 0x508C28
birth = 90 110 9 11 10 12
`;
