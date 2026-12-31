// Zurumon: a drop of yellow slime of our own, that spreads behind on the ground, with seven tips and loose drops. The jumps, the
// stretching and the sounds are the ones of Botamon, from the disc of Digimon World; it sleeps and faints as slime does, melting
// on the ground.
import * as A from "../lib/anim.js";
import { file, sizes, world, level, lift, faces, unpack, bytes, voice, picture } from "../lib/soft.js";
import { normals, tmd, resize, skin } from "../lib/mold.js";
import { TEXTURE, FIGURES, PALETTE, ICON } from "./zurumon_assets.js";
import { EGG } from "./zurumon_egg.js";

const SIZE = 0.85;      // of Botamon
const BOTAMON = 1, FLOOR = 44, TOP = -68, TURN = 125, TALL = 95 / (FLOOR - TOP);
// bones: 1 and 2 body, as in Botamon; then the end of the slime and the loose drops
// The edge of the slime on the ground, seen from above: its tips [x, z] and the valleys between them, from one side to the other
const TIPS = [[84, 34], [90, 100], [52, 160], [0, 182], [-52, 160], [-90, 100], [-84, 34]];
const VALLEYS = [[56, -4], [76, 64], [62, 118], [23, 146], [-23, 146], [-62, 118], [-76, 64], [-56, -4]], PIVOT = [0, 42, 40], SPLIT = 84;
// drop: place on the ground, from the middle of the body, radius, and how many frames later it follows
const DROPS = [[4, 220, 9, 4], [58, 204, 14, 3], [86, 142, 11, 3]];
const T0 = 3, D0 = T0 + 1, N = D0 + DROPS.length;
const EYES = [0, 1, 2, 3, 4, 5].map((i) => "60" + (i * 9).toString(16).padStart(2, "0") + "1c091d02");
const MOUTHS = ["003016083800", "003816083800", "163016083800", "163816083800"];
// eyes and mouth of Botamon (place in his texture) -> ours: open, drooping, closed, happy, angry, wide
const EYE = { 0x2a: 0, 0x0c: 4, 0x12: 1, 0x18: 1, 0x1e: 2, 0x24: 2 }, MOUTH = { 0x0c: 0, 0x12: 1, 0x18: 1, 0x1e: 2 };
const HAPPY = [5, 11, 42], ILL = [1, 14, 15, 16, 17, 18, 34], ANGRY = [33, 35, 36, 37, 46], STEPS = [2, 3, 4, 27, 35, 36];

const ease = (x) => { const t = Math.max(0, Math.min(1, x)); return t * t * (3 - 2 * t); };
// The whole slime is one skin of rings, from the top to the ground. In front it is a ball; behind, each ring goes further out and
// lower, until the last one draws the edge
// ring: [height in front, size of the ball there, height behind, how far it goes towards the edge]
const RINGS = [[-68, 0, -68, 0], [-66, 0.25, -66, 0], [-60, 0.5, -60, 0.01], [-50, 0.71, -49, 0.04], [-36, 0.88, -32, 0.1], [-20, 0.98, -12, 0.2], [-3, 1, 6, 0.35], [13, 0.95, 20, 0.55], [26, 0.83, 28, 0.78], [36, 0.69, 33, 0.94], [41, 0.6, 39, 1], [44, 0.54, 44, 0.97], [44, 0, 44, 0]];
function slime() {
  const edge = [], mix = (a, b, t) => a.map((x, i) => x + (b[i] - x) * t), polar = (q) => [Math.atan2(q[0], q[1]), Math.hypot(...q)];
  TIPS.forEach((t, i) => {
    const [a, b] = [VALLEYS[i], VALLEYS[i + 1]], mid = mix(a, b, 0.5), d = [t[0] - mid[0], t[1] - mid[1]], h = Math.hypot(...d), s = [-d[1] / h, d[0] / h], q = Math.sign((a[0] - mid[0]) * s[0] + (a[1] - mid[1]) * s[1]);
    const at = (k, w) => [mid[0] + d[0] * k + s[0] * q * w, mid[1] + d[1] * k + s[1] * q * w];
    edge.push([a, i], [at(0.55, 11), i], [at(0.92, 7), i], [t, i], [at(0.92, -7), i], [at(0.55, -11), i]);
  });
  edge.push([VALLEYS.at(-1), 6]);
  // the angle of each column (0 = behind), its edge, and the edge without the tips
  const plain = VALLEYS.map(polar), col = edge.map(([q, tip]) => {
    const [a, out] = polar(q), i = Math.max(0, Math.min(6, plain.findIndex((v) => v[0] <= a) - 1)), [u, v] = [plain[i], plain[i + 1]], t = Math.max(0, Math.min(1, (u[0] - a) / (u[0] - v[0])));
    return { a, out, flat: u[1] + (v[1] - u[1]) * t + 8, tip };
  });
  const first = col[0].a, FRONT = 15;
  for (let i = 1; i < FRONT; i++) col.push({ a: -first - (2 * Math.PI - 2 * first) * i / FRONT, out: 56, flat: 56, tip: -1 });
  const V = [], T = [], M = [], n = col.length;
  for (const [y, w, low, far] of RINGS) for (const { a, out, flat, tip } of col) {
    const front = Math.abs(Math.atan2(Math.sin(a), Math.cos(a))), b = ease((2.15 - front) / 1.0), ball = 70 * w, k = far * b, R = ball + (Math.max(ball, flat) - ball) * k + (out - flat) * k ** 4;
    const q = [R * Math.sin(a), R * Math.cos(a)];
    V.push([q[0], y + (low - y) * b, q[1]]);
    if (tip < 0) { M.push([0, 0]); continue; }
    const [tx, tz] = TIPS[tip], [v, u] = [VALLEYS[tip], VALLEYS[tip + 1]], ax = [tx - (v[0] + u[0]) / 2, tz - (v[1] + u[1]) / 2], h = Math.hypot(...ax), e = [q[0] - tx, q[1] - tz];
    M.push(low > 36 || low < 27 ? [0, 0] : [Math.max(0, 1 + (e[0] * ax[0] + e[1] * ax[1]) / h / 42), Math.min(1, Math.abs(e[0] * ax[1] - e[1] * ax[0]) / h / 13)]);
  }
  for (let i = 0; i < RINGS.length - 1; i++) for (let j = 0; j < n; j++) { const k = (j + 1) % n, a = i * n + j, b = i * n + k, c = a + n, d = b + n; T.push([a, b, c], [b, d, c]); }
  const N = normals({ V, T }), z = (t) => (V[t[0]][2] + V[t[1]][2] + V[t[2]][2]) / 3, tips = (t) => t.some((i) => M[i][0] > 0.3);
  // The end moves on its own. It begins under the skin of the body, so that nothing opens when it bends
  const under = V.map((p, i) => { const d = Math.max(0, Math.min(1, (SPLIT + 4 - p[2]) / 22)) * 5; return p.map((x, j) => x - N[i][j] * d - PIVOT[j]); });
  const base = (t) => Math.max(...t) >= n * (RINGS.length - 1), own = T.filter((t) => base(t) || z(t) <= SPLIT), rest = T.filter((t) => !base(t) && z(t) > SPLIT - 32), mine = (p, m, i) => mark(...M[i]);
  // only the points that each part uses: the others would count as its lowest place
  const some = (P, L, uv) => { const use = [...new Set(L.flat())], at = new Map(use.map((x, i) => [x, i])); return { V: use.map((i) => P[i]), N: use.map((i) => N[i]), T: L.map((t) => t.map((i) => at.get(i))), uv: (p, m, i) => uv(p, m, use[i]) }; };
  return [[some(V, own.filter((t) => !tips(t)), around), some(V, own.filter(tips), mine)], [some(under, rest, mine)]];
}
// a loose drop: flat, longer than wide, with an orange mark on top
function drop(r) {
  return skin([0, 1, 2, 3, 4, 5, 6].map((i) => Array.from({ length: 10 }, (_, j) => {
    const a = Math.PI * i / 6, b = Math.PI * 2 * j / 10, z = -Math.sin(a) * Math.cos(b);
    return [r * Math.sin(a) * Math.sin(b) * (1 - 0.25 * z), Math.min(0, -0.6 * r * Math.cos(a) - 0.45 * r), r * 1.3 * z];
  })));
}
const around = ([x, y, z]) => [Math.round(Math.atan2(Math.abs(x), -z) / Math.PI * TURN), Math.max(0, Math.min(95, Math.round((y - TOP) * TALL)))];
const part = (S, uv) => [{ ...S, N: normals(S), uv }];
const mark = (along, side) => [224 + Math.round(30 * side), 45 + Math.round(49 * Math.max(0, Math.min(1, along)))];
const marked = (r) => ([x, y, z]) => y > -0.7 * r ? mark(0, 0) : mark(0.74 + z / r * 0.35, Math.min(1, Math.abs(x) / r / 0.8));

// size of the body from key frames [frame, wide, high], the base always on the ground
function melt(c, keys) {
  for (let f = 1; f <= c.N; f++) {
    const i = Math.max(1, keys.findIndex((k) => k[0] >= f)), [a, b] = [keys[i - 1], keys[i]], t = ease((f - a[0]) / (b[0] - a[0])), [w, h] = [1, 2].map((j) => (a[j] + (b[j] - a[j]) * t) * 4096);
    c.r[f][1] = [0, 0, 0]; c.r[f][2] = [0, 0, 0]; c.l[f][1] = [0, Math.round(-FLOOR * h / 4096), 0]; c.l[f][2] = [0, 0, 0];
    c.s[f][1] = [4096, 4096, 4096]; c.s[f][2] = [w, h, w].map(Math.round);
  }
}
// the end flows all the time, and is pushed by the body: up when it falls, down when it jumps
function flow(M, c) {
  const round = c.loops.some((p) => p.s === 1 && p.e === c.N), P = c.N - 1;
  const y = (f) => c.l[round ? (f - 1 + 4 * P) % P + 1 : Math.max(1, Math.min(c.N, f))][1][1];
  for (let f = 1; f <= c.N; f++) {
    const t = 2 * Math.PI * (f - 1) * (round ? Math.max(1, Math.round(P / 24)) / P : 1 / 24), push = Math.max(-0.08, Math.min(0.12, (y(f - 1) - y(f - 3)) * 0.005));
    c.r[f][T0] = [push, 0.03 * Math.sin(t + 1), 0].map((x) => Math.round(x * 2048 / Math.PI));
    c.s[f][T0] = [1 + 0.015 * Math.sin(t), 1, 1 + 0.06 * Math.sin(t + 2)].map((x) => Math.round(4096 * x));
  }
  // away from the ground: towards the top of the head, or towards the base when the body is upside down
  const over = c.r.map((r, f) => r && world(M, r, c.l[f], c.s[f])[2].M[4] < 0 ? -1 : 1);
  lift(M, c, T0, (f, k) => { c.r[f][T0][0] += over[f] * k * 40; }, 9);
  for (const p of c.loops) for (const k of ["r", "s"]) c[k][p.e][T0] = c[k][p.s][T0].slice();
}
// The loose drops stay near the ground and follow the body some frames later. They hang from the first bone, so what the body
// does in between is taken away again.
function follow(M, c) {
  const round = c.loops.some((p) => p.s === 1 && p.e === c.N), P = c.N - 1, first = c.l[1][1], far = round ? c.l[c.N][1].map((x, i) => x - first[i]) : [0, 0, 0];
  const at = (f) => round && f < 1 ? c.l[f + P][1].map((x, i) => x - far[i]) : c.l[Math.max(1, f)][1];
  const high = Array.from({ length: c.N + 1 }, (_, f) => f && Math.max(0, -A.low({ ...M, n: 3 }, world(M, c.r[f], c.l[f], c.s[f]))));
  for (let f = 1; f <= c.N; f++) DROPS.forEach(([x, z, r, late], i) => {
    const b = D0 + i, g = round && f - late < 1 ? f - late + P : Math.max(1, f - late), p = at(f - late), s = c.s[g][1].map((v, j) => v * c.s[g][2][j] / 4096 / 4096), yaw = c.r[g][1][1] * Math.PI / 2048;
    const out = [x * (0.4 + 0.6 * s[0]), 0, z * (0.4 + 0.6 * s[2])], want = [p[0] + out[0] * Math.cos(yaw) + out[2] * Math.sin(yaw), -0.6 * high[g], p[2] - out[0] * Math.sin(yaw) + out[2] * Math.cos(yaw)];
    const Q = A.rot(c.r[f][1]), d = want.map((v, j) => v - c.l[f][1][j]);
    c.l[f][b] = [0, 1, 2].map((j) => Math.round((Q[j] * d[0] + Q[j + 3] * d[1] + Q[j + 6] * d[2]) * 4096 / Math.max(200, c.s[f][1][j])));
    c.r[f][b] = [0, 0, 0];
    c.s[f][b] = c.s[f][1].map((v) => Math.min(32000, Math.round(4096 * 4096 / Math.max(200, v))));
  });
  for (const p of c.loops) for (const k of ["l", "s"]) for (let b = D0; b < N; b++) c[k][p.e][b] = c[k][p.s][b].slice();
}

export async function build({ dw1 }, step) {
  const [mmd, bones] = await dw1.list.find((x) => x.num === BOTAMON).raw(), G = sizes(A.load(mmd, bones)), out = {};
  const pieces = [...slime(), ...DROPS.map((d) => part(drop(d[2]), marked(d[2])))];
  const sk = Uint8Array.from([255, 255, 255, 0, 0, 1, 1, 2, ...DROPS.flatMap((_, i) => [2 + i, 1])]);
  const place = [PIVOT, ...DROPS.map(() => [0, 0, 0])], whole = [4096, 4096, 4096];
  const copy = (g, f) => ({ r: [...g.r[f].map((x) => x.slice()), ...place.map(() => [0, 0, 0])], l: [...g.l[f].map((x) => x.slice()), ...place.map((x) => x.slice())], s: [...g.s[f].map((x) => x.slice()), ...place.map(() => whole.slice())] });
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
    if (k === 9) {      // a yawn, and then it melts and sleeps as a puddle
      melt(c, [[1, 1, 1], [8, 1.1, 0.88], [18, 0.86, 1.24], [25, 0.9, 1.16], [36, 1.22, 0.68], [42, 1.16, 0.74], [c.N, 1.36, 0.5]]);
      eyes = [[1, 0], [5, 1], [10, 2]]; mouths = [[1, 0], [9, 1], [13, 2], [24, 1], [29, 0]];
    } else if (k === 43) {      // it wavers and spreads on the ground
      melt(c, [[1, 1, 1], [5, 0.84, 1.24], [11, 1.3, 0.62], [15, 1.2, 0.74], [22, 1.62, 0.32], [c.N, 1.7, 0.27]]);
      eyes = [[1, 5], [9, 1], [15, 2]]; mouths = [[1, 2], [9, 3]];
    } else if (k === 44) {      // and gathers itself again
      melt(c, [[1, 1.7, 0.27], [8, 1.7, 0.27], [18, 1.35, 0.55], [26, 0.84, 1.26], [32, 1.1, 0.9], [c.N, 1, 1]]);
      eyes = [[1, 2], [12, 1], [24, 0]]; mouths = [[1, 3], [22, 0]];
    } else level(want, now, c.loops).forEach((y, i) => { c.l[i + 1][1][1] += y; });
    if (k === 0) eyes = [[1, 0], [19, 2], [21, 0]];
    if (HAPPY.includes(k)) eyes = eyes.map(([f, e]) => [f, e === 2 ? 3 : e]);
    if (ILL.includes(k)) mouths = [[1, 3]];
    if (ANGRY.includes(k)) eyes = eyes.map(([f, e]) => [f, e === 0 ? 4 : e]);
    if (k === 12) eyes = [[1, 5], [28, 0]];
    if (k === 13 || k === 7) eyes = [[1, 4], [c.N - 3, 0]];
    if (!eyes.length || eyes[0][0] > 1) eyes.unshift([1, 0]);
    if (!mouths.length || mouths[0][0] > 1) mouths.unshift([1, 0]);
    flow(M, c); follow(M, c);
    out[k] = faces(c, eyes, mouths, EYES, MOUTHS);
  }
  return { "ZURUMON.MMD": file(tmd(pieces, SIZE), resize(out, SIZE, STEPS), N), "ZURUMON.TIM": picture(unpack(TEXTURE), bytes(FIGURES), bytes(PALETTE)), "ZURUMON_skeleton.bin": sk, "ZURUMON_daily.VHB": await voice(dw1.disc), "icon.tim": bytes(ICON), "egg.tim": unpack(EGG), "digimon.txt": Uint8Array.from(TEXT, (c) => c.charCodeAt(0)) };
}
const TEXT = `# Zurumon, a model of our own with the movements and the sounds of Botamon
name = Zurumon
body = 1
care = 1
type = 3
level = 1
to = 194
bubble = 2 0 -94 0
mouth = 2 0 12 -60
loose = 3 3
# gray egg with purple bands, drawn in egg.tim; these colors are for a disc egg, when that file is missing
egg = 0 0x767676 0xF26AFF 0xCA62FF 0xB05DFF 0x8B49FF
birth = 90 110 12 9 10 9
`;
