// Pagumon: a body of our own, with two long ears that end in three points and are moved for each occasion. The jumps, the stretching
// and the sounds are the ones of Koromon, from the disc of Digimon World.
import * as A from "../lib/anim.js";
import { file, sizes, world, level, lift, swing, faces, unpack, bytes, voice, picture } from "../lib/soft.js";
import { normals, tmd, resize, skin, cross, unit } from "../lib/mold.js";
import { TEXTURE, FIGURES, PALETTE, ICON } from "./pagumon_assets.js";

const SIZE = 0.72;      // of Koromon
const KOROMON = 2, FLOOR = 68, TOP = -69, TURN = 150, TALL = 95 / (FLOOR - TOP), STEPS = [2, 3, 4, 27, 35, 36];
// bones: 1 and 2 body, as in Koromon; 3 to 5 right ear (+x), 6 to 8 left ear: each one goes up, then out, and ends in the hand
const N = 9, EARS = [[3, 4, 5], [6, 7, 8]], AT = [[36, -44, 4], [28, -20, 0], [35, 11, 0]];
// the middle of the ear from the head to where it splits, with the radius of each place; from there it goes on in three points, whose
// ends are seen from the last bone
const PATH = [[0, 0, 0, 27], [13, -15, 0, 27], [28, -20, 0, 25], [46, -16, 0, 23.5], [63, -9, 0, 23], [75, -4, 0, 24], [85, 0, 0, 26]];
const POINTS = [[68, -16, -2], [74, 9, 0], [67, 35, 2]], FLAT = 0.8;
const EYES = [0, 1, 2, 3, 4, 5].map((i) => "60" + (i * 9).toString(16).padStart(2, "0") + "1c091402"), MOUTHS = ["003016083000", "003816083000", "163016083000", "163816083000"];
// eyes and mouth of Koromon (place in his texture) -> ours: open, drooping, closed, happy, angry, wide; w, small, wide, grin
const EYE = { 0x0e: 4, 0x18: 1, 0x2c: 1, 0x22: 2, 0x36: 3, 0x2036: 0 }, MOUTH = { 0x22: 0, 0x0e: 1, 0x18: 2 };
const HAPPY = [5, 11, 42], ANGRY = [33, 35, 36, 46], ILL = [1, 3, 14, 15, 16, 17, 18, 34];

// The ears in each movement, in degrees: [frame, first part down, first part forward, second part down, hand down, second part and hand inward (0)], and what the left
// one does when it is not the same
const DOWN = [6, 0, 24, 18, 0], REST = [0, 0, 0, 0, 0], UP = [-30, 0, -22, -12, 0], GUARD = [0, 80, 4, 58, 16];
const still = (p) => [[1, ...p]];
const flap = (from, to, beat, a = UP, b = [16, 0, 14, 10]) => { const L = [[1, ...REST]]; for (let f = from, k = 0; f < to; f += beat, k++) L.push([f, ...k % 2 ? b : a]); return [...L, [to, ...REST]]; };
const POSES = {
  1: still(DOWN), 3: still(DOWN), 14: still(DOWN), 15: still(DOWN), 16: still([10, 6, 26, 24]), 17: still(DOWN), 18: still(DOWN), 34: still(DOWN),
  5: flap(5, 29, 5), 11: flap(6, 56, 6), 42: flap(6, 56, 6), 22: flap(6, 38, 8, [-14, 0, -10, 0], [10, 0, 8, 0]),
  7: [[1, ...REST], [5, ...DOWN], [17, ...DOWN], [21, ...REST]],
  8: [[1, ...REST], [8, -16, 0, -8, 0], [16, 10, 20, 20, 10], [28, -14, 0, -8, 0], [36, 10, 20, 20, 10], [50, -20, 0, -14, 0], [60, ...REST]],
  9: [[1, ...REST], [10, -28, 0, -16, -10], [22, -20, 0, -10, 0], [40, 4, 0, 14, 14]],
  10: [[1, ...REST], [10, 8, 10, 26, 20], [28, 8, 10, 26, 20], [32, ...UP], [47, ...REST]],
  12: [[1, ...REST], [4, -44, 0, -34, -16], [16, -36, 0, -28, -14], [40, ...REST]],
  13: [[1, ...REST], [6, 10, 20, 22, 16], [12, 10, 44, 22, 16], [18, 10, 14, 22, 16], [24, 10, 44, 22, 16], [30, 10, 14, 22, 16], [41, ...REST]],
  19: [[1, ...REST], [10, ...DOWN], [11, ...DOWN], [21, ...REST]],
  23: [[1, ...REST], [6, -26, 0, -16, 0], [26, -26, 0, -16, 0], [45, ...REST]],
  25: [[1, ...REST], [10, ...DOWN], [11, ...DOWN], [21, ...REST]],
  27: still([10, 44, 6, 8]),
  37: [[1, ...GUARD], [22, ...GUARD], [29, ...REST]],
  40: [[1, ...REST], [4, -34, -30, -20, 0], [14, ...DOWN], [31, ...REST]], 41: [[1, ...REST], [4, 6, 40, 10, 0], [14, ...DOWN], [31, ...REST]],
  43: [[1, ...REST], [6, -40, 0, -26, 0], [18, 0, 0, 10, 10], [37, 0, 0, 12, 10]],
  44: [[1, 0, 0, 12, 10], [18, ...DOWN], [26, ...UP], [42, ...REST]],
  46: [[1, ...REST], [8, -34, -34, -20, 0], [18, 10, 40, 0, 0], [30, 10, 40, 0, 0], [50, ...REST]],
};
const LEFT = { 23: [[1, ...REST], [6, 24, 0, 24, 0], [26, 24, 0, 24, 0], [45, ...REST]] };

function body() {
  const rows = [[-69, 0], [-67, 0.22], [-60, 0.45], [-48, 0.66], [-31, 0.83], [-11, 0.95], [9, 1], [27, 0.97], [43, 0.86], [56, 0.69], [68, 0.45], [68, 0]];
  return skin(rows.map(([y, w]) => Array.from({ length: 20 }, (_, j) => { const a = Math.PI * 2 * j / 20; return [88 * w * Math.sin(a), y, -84 * w * Math.cos(a)]; })));
}
// a round tube through the places of L: [x, y, z, radius]; flat: how thick from the front to the back
function tube(L, flat = FLAT, sides = 12) {
  const S = skin(L.map((p, i) => {
    const a = L[Math.max(0, i - 1)], b = L[Math.min(L.length - 1, i + 1)], dir = unit([0, 1, 2].map((j) => b[j] - a[j])), u = unit(cross(dir, [0, 0, 1])), v = cross(u, dir);
    return Array.from({ length: sides }, (_, j) => { const q = Math.PI * 2 * j / sides, c = Math.cos(q) * p[3], s = Math.sin(q) * p[3] * flat; return [0, 1, 2].map((k) => p[k] + u[k] * c + v[k] * s); });
  }));
  return S;
}
// a place of the ear, k from 0 to 6, on a curve through all of them
function curve(k) {
  const i = Math.min(PATH.length - 2, Math.floor(k)), t = k - i, [a, b, c, d] = [-1, 0, 1, 2].map((q) => PATH[Math.max(0, Math.min(PATH.length - 1, i + q))]);
  return b.map((x, j) => x + (c[j] - a[j]) * t / 2 + (2 * a[j] - 5 * x + 4 * c[j] - d[j]) * t * t / 2 + (3 * x - a[j] - 3 * c[j] + d[j]) * t * t * t / 2);
}
// The end of the ear, one skin: it gets wider and splits in three. The last ring of 16 places is shared by the three points, with
// one more place in each of the two valleys, so that nothing shows where they begin
function fork(o) {
  const V = [], T = [], add = (p) => V.push(p) - 1, cut = Math.acos(0.36), turn = [0, 0.33, 0.67, 1].map((t) => cut * t);
  const angles = [...turn, Math.PI / 2, ...turn.map((a) => Math.PI - a).reverse(), ...turn.slice(1).map((a) => Math.PI + a), Math.PI * 1.5, ...turn.slice(1).map((a) => Math.PI * 2 - a).reverse()];
  const join = (a, b) => a.forEach((x, i) => { const k = (i + 1) % a.length; T.push([x, a[k], b[i]], [a[k], b[k], b[i]]); });
  const frame = (k) => { const p = curve(k), q = curve(Math.min(6, k + 0.05)), g = curve(k - 0.05), d = unit([0, 1, 2].map((j) => q[j] - g[j])); return { p: p.map((x, j) => j < 3 ? x - o[j] : x), d }; };
  // up: from the middle to the upper edge of the ear
  const ring = (k, w, out = 0) => { const { p, d } = frame(k); return angles.map((a) => { const c = Math.cos(a) * p[3] * w, s = Math.sin(a) * p[3] * w * FLAT; return add([p[0] + d[0] * out * p[3] + d[1] * c, p[1] + d[1] * out * p[3] - d[0] * c, p[2] - s]); }); };
  const rows = [ring(4, 0.02, -1), ring(4, 0.55, -0.8), ring(4, 0.86, -0.4), ring(4, 1), ring(4.7, 1), ring(5.4, 1), ring(6, 1)];
  rows.slice(1).forEach((x, i) => join(rows[i], x));
  const L = rows.at(-1), { p, d } = frame(6), valley = [1, -1].map((s) => add([p[0] + d[0] * 2 + d[1] * s * 0.36 * p[3], p[1] + d[1] * 2 - d[0] * s * 0.36 * p[3], p[2]]));
  const loops = [[valley[0], ...L.slice(13), ...L.slice(0, 4)], [valley[0], L[3], L[4], L[5], valley[1], L[11], L[12], L[13]], [valley[1], ...L.slice(5, 12)]];
  loops.forEach((l, n) => {
    const from = [0, 1, 2].map((j) => l.reduce((s, i) => s + V[i][j], 0) / l.length), to = POINTS[n], dir = unit(to.map((x, j) => x - from[j])), long = Math.hypot(...to.map((x, j) => x - from[j]));
    const side = unit([dir[1], -dir[0], 0]), at = l.map((i) => { const q = V[i].map((x, j) => x - from[j]); return Math.atan2(-q[2], q[0] * side[0] + q[1] * side[1]); });
    let last = l;
    for (const [t, w, own] of [[0.3, 11.5, 0.6], [0.6, 11, 1], [0.82, 9.6, 1], [0.94, 6.2, 1], [1, 0.1, 1]]) {
      const now = l.map((i, q) => { const a = at[q], c = Math.cos(a) * w, s = Math.sin(a) * w * 0.95, m = from.map((x, j) => x + dir[j] * long * t); return add([0, 1, 2].map((j) => (m[j] + side[j] * c - (j === 2 ? s : 0)) * own + (V[i][j] + dir[j] * long * t) * (1 - own))); });
      join(last, now); last = now;
    }
  });
  return { V, T: T.map(([a, b, c]) => [a, c, b]) };
}
function ear(side) {
  const flip = (S) => side > 0 ? S : { V: S.V.map(([x, y, z]) => [-x, y, z]), T: S.T.map(([a, b, c]) => [a, c, b]) };
  // each piece is round at both ends, so that no hole shows when it bends
  const piece = (from, to, o) => {
    const at = (k, w, out = 0) => { const p = curve(k), e = 0.05, q = curve(Math.min(6, k + e)), g = curve(Math.max(0, k - e)), dir = unit([0, 1, 2].map((j) => q[j] - g[j])); return [0, 1, 2].map((j) => p[j] - o[j] + dir[j] * out * p[3]).concat(p[3] * w); };
    return tube([at(from, 0, -1), at(from, 0.55, -0.8), at(from, 0.86, -0.4), ...[0, 0.33, 0.67, 1].map((t) => at(from + (to - from) * t, 1)), at(to, 0.86, 0.4), at(to, 0.55, 0.8), at(to, 0, 1)]);
  };
  const O = [[0, 0, 0], AT[1], AT[1].map((x, j) => x + AT[2][j])], parts = [piece(0, 2, O[0]), piece(2, 4, O[1]), fork(O[2])];
  // the texture goes along the ear; the end of each point is light blue
  return parts.map((L, i) => {
    const S = flip(L), along = ([x, y]) => i < 2 ? (O[i][0] + Math.abs(x)) / 170 : Math.abs(x) < 22 ? 0.4 + Math.abs(x) / 110 : 0.6 + 0.4 * Math.hypot(Math.abs(x) - 22, y - 9) / 50;
    return [{ ...S, N: normals(S), uv: (p) => [224, Math.round(45 + 49 * Math.max(0, Math.min(1, along(p))))] }];
  });
}
const around = ([x, y, z]) => [Math.round(Math.atan2(Math.abs(x), -z * 88 / 84) / Math.PI * TURN), Math.max(0, Math.min(95, Math.round((y - TOP) * TALL)))];

const ease = (x) => { const t = Math.max(0, Math.min(1, x)); return t * t * (3 - 2 * t); };
function pose(L, f) {
  const i = L.findIndex((k) => k[0] >= f);
  if (i <= 0) return (i ? L.at(-1) : L[0]).slice(1);
  const [a, b] = [L[i - 1], L[i]], t = ease((f - a[0]) / (b[0] - a[0]));
  return [1, 2, 3, 4, 5].map((j) => (a[j] || 0) + ((b[j] || 0) - (a[j] || 0)) * t);
}
function ears(M, c, k) {
  const calm = STEPS.includes(k), P = c.N - 1, deg = 2048 / 180;
  EARS.forEach((chain, n) => {
    const side = n ? -1 : 1, keys = (n && LEFT[k]) || POSES[k] || still(REST);
    swing(M, c, chain, calm ? { gain: 0.0012, most: 0.07, sway: 0.02 } : { gain: 0.0025, most: 0.13, sway: 0.025 });
    for (let f = 1; f <= c.N; f++) {
      const [down, ahead, second, hand, inward = 0] = pose(keys, f), beat = calm && k !== 27 ? 11 * Math.sin(4 * Math.PI * (f - 1) / P) : 0;
      [[down + beat, ahead], [second + beat * 0.8, inward], [hand + beat * 0.6, inward * 0.8]].forEach(([z, y], i) => { const r = c.r[f][chain[i]]; r[1] = Math.round(side * y * deg); r[2] = Math.round(r[2] + side * z * deg); });
    }
  });
  // away from the ground: towards the top of the head, or towards the chin when the body is upside down
  const over = c.r.map((r, f) => r && world(M, r, c.l[f], c.s[f])[2].M[4] < 0 ? -1 : 1);
  EARS.forEach((e, n) => lift(M, c, e[0], (f, k) => { c.r[f][e[0]][2] -= (n ? -1 : 1) * over[f] * k * 60; }));
  for (const p of c.loops) if (p.e <= c.N) for (const b of EARS.flat()) c.r[p.e][b] = c.r[p.s][b].slice();
}

export async function build({ dw1 }, step) {
  const [mmd, bones] = await dw1.list.find((x) => x.num === KOROMON).raw(), G = sizes(A.load(mmd, bones)), B = body(), out = {};
  const pieces = [[{ ...B, N: normals(B), uv: around }], ...ear(1), ...ear(-1)], sk = Uint8Array.from([255, 255, 255, 0, 0, 1, ...EARS.flatMap((e, n) => e.flatMap((b, i) => [1 + n * 3 + i, i ? b - 1 : 2]))]);
  const place = [1, -1].flatMap((s) => AT.map(([x, y, z]) => [s * x, y, z])), whole = [4096, 4096, 4096];
  const copy = (g, f) => ({ r: [...g.r[f].slice(0, 3).map((x) => x.slice()), ...place.map(() => [0, 0, 0])], l: [...g.l[f].slice(0, 3).map((x) => x.slice()), ...place.map((x) => x.slice())], s: [...g.s[f].slice(0, 3).map((x) => x.slice()), ...place.map(() => whole)] });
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
    level(want, now, c.loops).forEach((y, i) => { c.l[i + 1][1][1] += y; });
    ears(M, c, k);
    let eyes = g.tex.filter((t) => t.b[5] === 2).map((t) => [t.f, EYE[t.b[0] << 8 | t.b[1]]]), mouths = g.tex.filter((t) => t.b[5] === 0).map((t) => [t.f, MOUTH[t.b[1]]]);
    if (!HAPPY.includes(k)) eyes = eyes.map(([f, e]) => [f, e === 3 ? 2 : e]);
    if (k === 0) { eyes = [[1, 0], [14, 2], [16, 0]]; mouths = [[1, 0]]; }
    if (ANGRY.includes(k)) eyes = eyes.map(([f, e]) => [f, e === 0 ? 4 : e]);
    if (ANGRY.includes(k) && k !== 46 || k === 37) mouths = [[1, 3]];      // a grin for the enemy
    if (k === 42) mouths = [[1, 0], [6, 3]];
    if (k === 11) mouths = [[1, 0], [7, 2], [20, 0], [35, 2], [48, 0]];
    if (ILL.includes(k)) eyes = [[1, 1]];
    if (k === 37) eyes = [[1, 4]];
    if (k === 12) eyes = [[1, 5], [36, 0]];
    if (!eyes.length || eyes[0][0] > 1) eyes.unshift([1, 0]);
    if (!mouths.length || mouths[0][0] > 1) mouths.unshift([1, 0]);
    out[k] = faces(c, eyes, mouths, EYES, MOUTHS);
  }
  return { "PAGUMON.MMD": file(tmd(pieces, SIZE), resize(out, SIZE, STEPS), N), "PAGUMON.TIM": picture(unpack(TEXTURE), bytes(FIGURES), bytes(PALETTE)), "PAGUMON_skeleton.bin": sk, "PAGUMON_daily.VHB": await voice(dw1.disc), "icon.tim": bytes(ICON), "digimon.txt": Uint8Array.from(TEXT, (c) => c.charCodeAt(0)) };
}
const TEXT = `# Pagumon, a model of our own with the movements and the sounds of Koromon
name = Pagumon
body = 2
care = 2
type = 3
level = 2
from = 193
to = 80 96 4 195
bubble = 2 0 -106 0
mouth = 2 0 9 -65
loose = 3 8
`;
