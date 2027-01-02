// Minomon: a body of our own, a green head with two little arms in a cocoon of red scales, that stands and hops on its tip, and a
// thread on the head. The jumps, the stretching and the sounds are the ones of Koromon, from the disc of Digimon World.
import * as A from "../lib/anim.js";
import { file, sizes, world, level, lift, swing, faces, pose, unpack, bytes, voice, picture } from "../lib/soft.js";
import { normals, tmd, resize, skin, tube, mirror, cross, sub, dot } from "../lib/mold.js";
import { TEXTURE, FIGURES, PALETTE, ICON } from "./minomon_assets.js";

const SIZE = 0.88;      // of Koromon
const KOROMON = 2, FLOOR = 68, TOP = -98, CHIN = -14, TURN = 125, TALL = 95 / (CHIN - TOP), WIDE = 52, DEEP = 49, STEPS = [2, 3, 4, 27, 35, 36];
// bones: 1 and 2 head, as in Koromon; 3 cocoon, 4 and 5 arms (+x, -x), 6 and 7 ears, 8 to 10 thread
const COCOON = 3, ARMS = [4, 5], EARS = [6, 7], THREAD = [8, 9, 10], N = 11;
// the nose, which is the mouth too: a low bump, seen from the side
const NOSE = { at: [0, -42, -44], size: [0.88, 0.98, 0.72] };
const PARENT = [2, 2, 2, 2, 2, 2, 8, 9], AT = [[0, -34, 0], [25, -24, -39], [-25, -24, -39], [24, -84, 2], [-24, -84, 2], [0, -96, 2], [5, -34, 3], [16, -22, 0]];
const EYES = [0, 1, 2, 3, 4, 5].map((i) => "60" + (i * 9).toString(16).padStart(2, "0") + "1c091f02"), MOUTHS = ["0030", "0038", "1830", "1838"].map((h) => h + "18083438");
// eyes and mouth of Koromon (place in his texture) -> ours: open, drooping, closed, happy, angry, wide; the seam of the nose closed, a little open, wide, tight
const EYE = { 0x0e: 4, 0x18: 1, 0x2c: 1, 0x22: 2, 0x36: 3, 0x2036: 0 }, MOUTH = { 0x22: 0, 0x0e: 1, 0x18: 2 };
const HAPPY = [5, 11, 42], ANGRY = [33, 35, 36, 46], ILL = [1, 3, 14, 15, 16, 17, 18, 34];

// Arms and ears in each movement, in degrees: [frame, arms forward, arms out, ears down, ears back]
const REST = [0, 0, 0, 0], LOW = [-8, 0, 60, 10], UP = [30, 75, -14, 0], GUARD = [110, -22, 34, 20];
const still = (p) => [[1, ...p]];
const wave = (from, to, beat) => { const L = [[1, ...REST]]; for (let f = from, k = 0; f < to; f += beat, k++) L.push([f, ...k % 2 ? [20, 25, 12, 0] : UP]); return [...L, [to, ...REST]]; };
const sad = (n) => [[1, ...REST], [7, ...LOW], [n - 5, ...LOW], [n, ...REST]];
const POSES = (k, n) => ({
  1: still(LOW), 3: still(LOW), 14: still(LOW), 15: still([30, -18, 34, 8]), 16: still([24, -20, 30, 8]), 17: still(LOW), 18: still(LOW), 34: still(LOW),
  5: wave(5, n, 5), 11: wave(6, n, 6), 42: wave(6, n, 6), 22: wave(6, n, 8), 7: sad(n), 19: sad(n), 25: sad(n),
  8: [[1, ...REST], [8, 95, -16, 0, 0], [n - 12, 95, -16, 0, 0], [n, ...REST]],
  9: [[1, ...REST], [10, 35, 60, -10, 0], [22, 20, 40, 0, 0], [40, ...LOW]],
  12: [[1, ...REST], [4, 40, 80, -20, 0], [16, 30, 60, -14, 0], [n, ...REST]],
  13: [[1, ...REST], [6, 50, 55, 14, 0], [12, 50, 5, 14, 0], [18, 50, 55, 14, 0], [24, 50, 5, 14, 0], [30, 50, 55, 14, 0], [n, ...REST]],
  27: still([95, 0, 6, 10]), 37: [[1, ...GUARD], [n - 7, ...GUARD], [n, ...REST]],
  40: [[1, ...REST], [4, 50, 60, -10, 30], [14, ...LOW], [n, ...REST]], 41: [[1, ...REST], [4, 50, 60, 10, -20], [14, ...LOW], [n, ...REST]],
  43: [[1, ...REST], [6, 50, 70, -14, 0], [18, 10, 30, 36, 10]], 44: [[1, 10, 30, 36, 10], [18, ...LOW], [26, ...UP], [n, ...REST]],
  46: [[1, ...REST], [8, -20, 50, 0, 30], [18, 80, 20, 10, 0], [30, 80, 20, 10, 0], [n, ...REST]],
})[k] || still(REST);

const turn = (n, f) => Array.from({ length: n }, (_, j) => f(Math.PI * 2 * j / n));
function head() {
  const H = (CHIN - TOP) / 2, M = (CHIN + TOP) / 2;
  return skin([0, 1, 2, 3, 4, 5, 6].map((i) => { const a = Math.PI * i / 6, w = 1.03 * Math.sin(a) ** 0.9; return turn(12, (b) => [WIDE * w * Math.sin(b), M - H * Math.cos(a), -DEEP * w * Math.cos(b)]); }));
}
const ball = (r) => skin([0, 1, 2, 3, 4].map((i) => turn(8, (b) => { const a = Math.PI * i / 4; return [r * Math.sin(a) * Math.sin(b), -r * Math.cos(a), -r * Math.sin(a) * Math.cos(b)]; })));
const ear = () => tube([[-4, 6, 0, 9], [7, -14, 0, 10], [25, -34, 0, 10], [50, -51, 0, 0.1]], 0.55, 4);
const arm = () => tube([[-2, -7, 5, 9], [1, 9, -3, 11], [3, 20, -8, 8.5], [4, 27, -10, 0.1]], 1, 5);
const thread = (L) => tube(L.map(([x, y, r]) => [x, y, 0, r]), 1, 3);
// The cocoon: a dark core, and rings of scales that stand out and point down, each ring over the next. Seen from its bone, in the neck
function cocoon() {
  const O = AT[0][1], bottom = FLOOR - O, core = [[3, 36], [30, 40], [66, 24], [bottom - 2, 0]];
  const wide = (y) => { const i = Math.max(1, core.findIndex((c) => c[0] >= y)), [a, b] = [core[i - 1], core[i]]; return a[1] + (b[1] - a[1]) * (y - a[0]) / (b[0] - a[0]); };
  const inner = skin(core.map(([y, r]) => turn(8, (b) => [r * Math.sin(b), y, -r * Math.cos(b)])));
  const V = [], T = [], Q = [], P = [];
  // ring: [height of the base, scales, how long, how far the tip stands out, turn]
  [[5, 8, 44, 27, 0.5], [28, 8, 42, 24, 0], [52, 6, 40, 17, 0.5]].forEach(([y, n, long, out, shift], ring) => {
    for (let j = 0; j < n; j++) {
      const a = Math.PI * 2 * (j + shift) / n, half = Math.PI / n * 1.5, uneven = 1 + 0.13 * Math.sin(j * 2.4 + ring * 1.7);
      const on = (b, r, h) => [Math.sin(b) * r, h, -Math.cos(b) * r], r0 = wide(y), end = y + long * uneven, rt = wide(Math.min(90, end)) + out * uneven;
      const pts = [on(a - half, r0 - 2, y - 2), on(a + half, r0 - 2, y - 2), on(a, r0 + 8, y - 4), on(a - half * 0.85, r0 + out * 0.38, y + long * 0.42), on(a + half * 0.85, r0 + out * 0.38, y + long * 0.42), on(a, r0 + out * 0.5 + 8, y + long * 0.4), on(a, rt, end), on(a, r0 - 3, y + long * 0.55)];
      const uv = [[0.1, 0], [0.9, 0], [0.5, 0], [0, 0.42], [1, 0.42], [0.5, 0.42], [0.5, 1], [0.5, 0.3]], mid = on(a, r0 * 0.6, y + long * 0.3);
      const tile = (j * 3 + ring * 2) % 4;
      for (const t of [[0, 5, 6], [0, 1, 5], [5, 1, 6], [0, 6, 1]]) {
        const p = t.map((i) => pts[i]), m = cross(sub(p[2], p[0]), sub(p[1], p[0])), c = [0, 1, 2].map((i) => (p[0][i] + p[1][i] + p[2][i]) / 3), o = V.length, under = t.includes(7);
        // clockwise from outside, and each face with points of its own: the scales have hard edges
        const q = dot(m, sub(c, mid)) < 0 ? [t[0], t[2], t[1]] : t;
        q.forEach((i) => { V.push(pts[i]); Q.push(under ? [0.5, 0.02] : uv[i]); P.push(tile); });
        T.push([o, o + 1, o + 2]);
      }
    }
  });
  const S = { V, T };
  return [{ ...inner, N: normals(inner), pal: 1, uv: () => [144, 1] }, { ...S, N: normals(S), pal: 1, uv: (_, n, i) => [128 + (P[i] & 1) * 32 + Math.round(1 + 29 * Q[i][0]), (P[i] >> 1) * 48 + Math.round(1 + 45 * Q[i][1])] }];
}
const around = ([x, y, z]) => [Math.round(Math.atan2(Math.abs(x), -z * WIDE / DEEP) / Math.PI * TURN), Math.max(0, Math.min(95, Math.round((y - TOP) * TALL)))];
const part = (S, uv, pal = 0) => [{ ...S, N: normals(S), uv, pal }], clamp = (x) => Math.max(0, Math.min(1, x));
// in the corner of the texture: the front of the nose, then plain skin and the thread
const nose = ([x, y, z]) => z > 4 ? [226, 53] : [Math.round(239.5 + x / 18 * 15), Math.round(63.5 + y / 18 * 11)];
const green = (long) => ([x, y]) => [Math.round(196 + 24 * clamp((y + long) / long)), 82], line = (from) => ([, y]) => [Math.round(194 + 58 * clamp(from + clamp(-y / 36) / 3)), 92];

function limbs(M, c, k) {
  const calm = STEPS.includes(k), deg = 2048 / 180, keys = POSES(k, c.N);
  swing(M, c, [COCOON], { gain: 0.0006, most: 0.05, sway: 0 });
  swing(M, c, THREAD, calm ? { gain: 0.003, most: 0.16, sway: 0.05 } : { gain: 0.006, most: 0.3, sway: 0.06 });
  [...ARMS, ...EARS].forEach((b, i) => swing(M, c, [b], { gain: 0.0015, most: 0.1, sway: 0.03, side: i % 2 ? -1 : 1 }));
  for (let f = 1; f <= c.N; f++) {
    const [ahead, out, down, back] = pose(keys, f, 4);
    ARMS.forEach((b, i) => { const r = c.r[f][b], s = i ? -1 : 1; r[0] += Math.round(-ahead * deg); r[2] += Math.round(-s * out * deg); });
    EARS.forEach((b, i) => { const r = c.r[f][b], s = i ? -1 : 1; r[0] += Math.round(-back * deg); r[2] += Math.round(s * down * deg); });
  }
}

export async function build({ dw1 }, step) {
  const [mmd, bones] = await dw1.list.find((x) => x.num === KOROMON).raw(), G = sizes(A.load(mmd, bones)), out = {}, e = ear(), a = arm();
  const nosed = ball(18), face = nosed.V.map((p) => p.map((x, j) => x * NOSE.size[j] + NOSE.at[j]));
  const pieces = [part(head(), around), cocoon(), part(a, green(22)), part(mirror(a), green(22)), part(e, green(40)), part(mirror(e), green(40)),
    part(thread([[0, 6, 3], [5, -34, 2.6]]), line(0), 1), part(thread([[0, 1, 2.6], [16, -22, 2.8]]), line(1 / 3), 1), part(thread([[0, 1, 2.8], [6, -19, 2.3], [22, -38, 0.1]]), line(2 / 3), 1)];
  pieces[0].push({ V: face, T: nosed.T, N: normals(nosed), uv: (p) => nose(p.map((x, j) => (x - NOSE.at[j]) / NOSE.size[j])) });
  const sk = Uint8Array.from([255, 255, 255, 0, 0, 1, ...PARENT.flatMap((p, i) => [1 + i, p])]), whole = [4096, 4096, 4096];
  const copy = (g, f) => ({ r: [...g.r[f].slice(0, 3).map((x) => x.slice()), ...AT.map(() => [0, 0, 0])], l: [...g.l[f].slice(0, 3).map((x) => x.slice()), ...AT.map((x) => x.slice())], s: [...g.s[f].slice(0, 3).map((x) => x.slice()), ...AT.map(() => whole)] });
  const start = { N: 1, r: [], l: [], s: [], loops: [], sounds: [], tex: [] }, one = copy(G.clips[0], 1);
  for (const k of "rls") start[k][1] = one[k];
  // the head and the cocoon hold the body up
  const M = A.load(file(tmd(pieces), { 0: start }, N), sk), low = (D, c, f, n) => A.low({ ...D, n }, world(D, c.r[f], c.l[f], c.s[f])), floor = low(G, G.clips[0], 1, 3);
  step(0.5);
  for (const k of Object.keys(G.clips).map(Number)) {
    const g = G.clips[k], c = { N: g.N, r: [], l: [], s: [], loops: g.loops, sounds: g.sounds }, want = [], now = [];
    for (let f = 1; f <= g.N; f++) {
      const x = copy(g, f);
      for (const q of "rls") c[q][f] = x[q];
    }
    limbs(M, c, k);
    for (let f = 1; f <= g.N; f++) { want.push(Math.min(2, low(G, g, f, 3) - floor)); now.push(low(M, c, f, 4)); }
    level(want, now, c.loops).forEach((y, i) => { c.l[i + 1][1][1] += y; });
    const over = c.r.map((r, f) => r && world(M, r, c.l[f], c.s[f])[2].M[4] < 0 ? -1 : 1);
    EARS.forEach((b, i) => lift(M, c, b, (f, q) => { c.r[f][b][2] -= (i ? -1 : 1) * over[f] * q * 50; }));
    ARMS.forEach((b, i) => lift(M, c, b, (f, q) => { c.r[f][b][2] -= (i ? -1 : 1) * over[f] * q * 50; }));
    lift(M, c, THREAD[0], (f, q) => THREAD.forEach((b, i) => { c.r[f][b][0] += over[f] * q * (i ? 25 : 60); }), 20);
    for (const p of c.loops) if (p.e <= c.N) for (let b = COCOON; b < N; b++) c.r[p.e][b] = c.r[p.s][b].slice();
    let eyes = g.tex.filter((t) => t.b[5] === 2).map((t) => [t.f, EYE[t.b[0] << 8 | t.b[1]]]), mouths = g.tex.filter((t) => t.b[5] === 0).map((t) => [t.f, MOUTH[t.b[1]]]);
    if (!HAPPY.includes(k)) eyes = eyes.map(([f, e]) => [f, e === 3 ? 2 : e]);
    if (k === 0) { eyes = [[1, 0], [14, 2], [16, 0]]; mouths = [[1, 0]]; }
    if (ANGRY.includes(k)) eyes = eyes.map(([f, e]) => [f, e === 0 ? 4 : e]);
    if (ANGRY.includes(k) && k !== 46 || k === 37) mouths = [[1, 3]];
    if (ILL.includes(k)) eyes = [[1, 1]];
    if (k === 37) eyes = [[1, 4]];
    if (k === 12) eyes = [[1, 5], [36, 0]];
    if (!eyes.length || eyes[0][0] > 1) eyes.unshift([1, 0]);
    if (!mouths.length || mouths[0][0] > 1) mouths.unshift([1, 0]);
    out[k] = faces(c, eyes, mouths, EYES, MOUTHS);
  }
  return { "MINOMON.MMD": file(tmd(pieces, SIZE), resize(out, SIZE, STEPS), N), "MINOMON.TIM": picture(unpack(TEXTURE), bytes(FIGURES), bytes(PALETTE)), "MINOMON_skeleton.bin": sk, "MINOMON_daily.VHB": await voice(dw1.disc), "icon.tim": bytes(ICON), "digimon.txt": Uint8Array.from(TEXT, (c) => c.charCodeAt(0)) };
}
const TEXT = `# Minomon, a model of our own with the movements and the sounds of Koromon
name = Minomon
body = 2
care = 2
type = 1
level = 2
from = 196
to = 46 111 198
bubble = 2 0 -140 0
mouth = 2 0 -42 -60
loose = 4 10
`;
