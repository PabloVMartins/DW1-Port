// Veedramon: model and special attacks from Digital Card Battle. The rest are the animations of Greymon, whose
// skeleton has the same joints in almost the same places.
import { convert, sample } from "../lib/own.js";
import { reorder } from "../lib/order.js";
import * as A from "../lib/anim.js";
import { feet, ik } from "../lib/fix.js";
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

const copy = (c) => ({ ...c, bytes: undefined, r: c.r.map((f) => f.map((x) => x.slice())), l: c.l.map((f) => f.map((x) => x.slice())) });
const smooth = (k) => k <= 0 ? 0 : k >= 1 ? 1 : k * k * (3 - 2 * k);
const slerp = (a, b, k, prev) => {
  const p = A.quat(a);
  let q = A.quat(b);
  if (p.reduce((s, x, i) => s + x * q[i], 0) < 0) q = q.map((x) => -x);
  const r = p.map((x, i) => x + (q[i] - x) * k), l = Math.hypot(...r);
  return A.angles(A.qm(r.map((x) => x / l)), prev, 1e-6);
};
const ap = (m, v) => [0, 3, 6].map((i) => m[i] * v[0] + m[i + 1] * v[1] + m[i + 2] * v[2]);
const TAIL_BONES = [12, 13, 14], HEAD_BONES = [4, 5], ARM_BONES = [[6, 7, 8], [9, 10, 11]], LEG_BONES = [[15, 16, 17], [18, 19, 20]], SIZE = 0.97;
const lowest = (M, W, bones) => { let y = -1e9; for (const b of bones) for (const p of M.V[b]) y = Math.max(y, ap(W[b].M, p)[1] + W[b].t[1]); return y; };
const others = (M, skip) => M.V.map((_, b) => b).filter((b) => b && !skip.includes(b));
const spread = (a, n) => a.map((_, f) => { let t = 0, w = 0; for (let q = -n; q <= n; q++) { const k = n + 1 - Math.abs(q); t += k * a[Math.max(0, Math.min(a.length - 1, f + q))]; w += k; } return t / w; });

// What touches the ground is the body, as in Greymon: the horns and the tail of this one are longer or lower, and the
// body would stand or lie in the air on top of them.
function ground(M, c, G, g, skip) {
  const o = copy(c), mine = others(M, [...TAIL_BONES, ...HEAD_BONES, ...skip]), his = others(G, [4, 5, 15, 16, 17]), d = [];
  for (let f = 1; f <= c.N; f++) d.push(Math.min(8, SIZE * lowest(G, A.world(G, g.r[f], g.l[f]), his)) - lowest(M, A.world(M, c.r[f], c.l[f]), mine));
  spread(d, 1).forEach((x, i) => { o.l[i + 1][1][1] += Math.round(x + 1e-6); });
  return o;
}
// turns `joint` around the axis that goes from side to side of the body until the bones that follow it leave the ground
// (`low`: how far they may go below it; negative: how far above it they stay)
function clear(M, c, joint, bones, most, low = 8) {
  const o = copy(c), turned = (f, a) => {
    const W = A.world(M, c.r[f], c.l[f]), x = [W[1].M[0], W[1].M[3], W[1].M[6]], s = Math.sin(a / 2), q = [x[0] * s, x[1] * s, x[2] * s, Math.cos(a / 2)];
    return A.mul(A.tr(W[M.par[joint]].M), A.mul(A.qm(q), W[joint].M));
  }, deep = (f, a) => { const r = c.r[f].slice(); r[joint] = A.angles(turned(f, a), c.r[f][joint], 1e-6); return lowest(M, A.world(M, r, c.l[f]), bones); };
  // the smallest turn that is enough; in frames that follow each other, always to the same side
  const need = Array(c.N).fill(0), turn = (f, w) => { let a = 0, best = deep(f, 0); for (let t = 0.05; t <= most && best > low; t += 0.05) { const y = deep(f, w * t); if (y < best) { best = y; a = w * t; } } return [a, best]; };
  for (let f = 1; f <= c.N; f++) {
    const run = [];
    while (f <= c.N && deep(f, 0) > low) run.push(f++);
    if (!run.length) continue;
    const [p, n] = [1, -1].map((w) => run.map((g) => turn(g, w))), bad = (t) => Math.max(...t.map((x) => x[1])) * 10 + Math.max(...t.map((x) => Math.abs(x[0])));
    (bad(p) <= bad(n) ? p : n).forEach((x, k) => { need[run[k] - 1] = x[0]; });
  }
  const wide = need.map((_, i) => { let m = 0; for (let q = -2; q <= 2; q++) { const v = need[i + q] || 0; if (Math.abs(v) > Math.abs(m)) m = v; } return m; });
  spread(wide, 2).forEach((a, i) => { if (a) o.r[i + 1][joint] = A.angles(turned(i + 1, a), i ? o.r[i][joint] : c.r[1][joint], 1e-6); });
  for (const p of c.loops) if (p.e <= c.N) o.r[p.e][joint] = o.r[p.s][joint].slice();
  return o;
}
// Animations on the spot: the hips go up and down as much as in Greymon (`down`: how much of the way down), and the legs
// follow with the feet where they are.
function hips(M, c, rest, G, g, g0, down) {
  const o = copy(c), at = (m, q, f, b) => A.world(m, q.r[f], q.l[f])[b].t[1], y0 = at(M, rest, 1, 1), h0 = at(G, g0, 1, MAP[0]);
  for (let f = 1; f <= c.N; f++) {
    const W = A.world(M, c.r[f], c.l[f]), d = SIZE * (at(G, g, f, MAP[0]) - h0);
    o.l[f][1][1] += Math.round(y0 + (d > 0 ? d * down : d) - W[1].t[1] + 1e-6);
    for (const L of LEG_BONES) ik(M, o, f, L, W[L[2]].t, W[L[2]].M);
  }
  return o;
}
// The arms are longer than the ones of Greymon: when the body bends, the elbows bend too and the hands stay above the ground.
function hands(M, c) {
  const o = copy(c);
  for (const L of ARM_BONES) {
    const up = [];
    for (let f = 1; f <= c.N; f++) up.push(Math.max(0, lowest(M, A.world(M, c.r[f], c.l[f]), L.slice(1)) + 3));
    const wide = up.map((_, i) => Math.max(...[-1, 0, 1].map((q) => up[i + q] || 0)));
    spread(wide, 1).forEach((y, i) => {
      if (y < 0.5) return;
      const W = A.world(M, c.r[i + 1], c.l[i + 1]), t = W[L[2]].t;
      ik(M, o, i + 1, L, [t[0], t[1] - y, t[2]], W[L[2]].M);
    });
  }
  for (const p of c.loops) if (p.e <= c.N) for (const b of ARM_BONES.flat()) o.r[p.e][b] = o.r[p.s][b].slice();
  return o;
}
// When the chest bends, the waist opens on the opposite side. The chest turns around the edge of that side instead of its
// center, so that it stays inside the hips, and sinks a little into them.
function waist(M, c) {
  const o = copy(c);
  for (let f = 1; f <= c.N; f++) {
    const R = A.rot(c.r[f][2]), t = ap(R, [0, -1, 0]), n = Math.hypot(t[0], t[2]), p = [-52 * t[0] / (n + 0.06), 14, -52 * t[2] / (n + 0.06)], q = ap(R, p);
    o.l[f][2] = c.l[f][2].map((x, i) => Math.round(x + p[i] - q[i] + (i === 1 ? 9 * Math.min(1, n / 0.2) : 0) + 1e-6));
  }
  return o;
}
// starts and ends in the pose `ref`, mixing over `inn` and `out` frames; the feet stay on the ground when `ground`
function join(M, c, ref, inn, out, ground) {
  const o = copy(c), floor = A.low(M, A.world(M, ref.r, ref.l));
  for (let f = 1; f <= c.N; f++) {
    const k = Math.max(inn ? 1 - smooth((f - 1) / inn) : 0, out ? 1 - smooth((c.N - f) / out) : 0);
    if (k) for (let b = 1; b < M.n; b++) {
      o.r[f][b] = slerp(c.r[f][b], ref.r[b], k, f > 1 ? o.r[f - 1][b] : ref.r[b]);
      o.l[f][b] = c.l[f][b].map((x, i) => Math.round(x + (ref.l[b][i] - x) * k));
    }
    const y = floor - A.low(M, A.world(M, o.r[f], o.l[f]));
    if (ground || y < 0) o.l[f][1][1] += Math.round(y + 1e-6);      // a leap can be above the ground, never below
  }
  return o;
}
// frames of an original animation at the times given by keys [frame here, frame in the original]; the body stays in place
function cut(m, clip, N, keys) {
  const F = [], c = m.clips[clip];
  for (let f = 1; f <= N; f++) {
    let i = 0;
    while (i < keys.length - 2 && f > keys[i + 1][0]) i++;
    const [a, x] = keys[i], [b, y] = keys[i + 1], r = sample(m, c, x + (y - x) * Math.max(0, Math.min(1, (f - a) / (b - a))));
    r[0][0][0] = r[0][0][2] = 0;
    F.push(r);
  }
  return F;
}
const steps = (N, keys) => {
  const z = (f) => { let i = 0; while (i < keys.length - 2 && f > keys[i + 1][0]) i++; const [a, x] = keys[i], [b, y] = keys[i + 1]; return x + (y - x) * Math.max(0, Math.min(1, (f - a) / (b - a))); };
  return Array.from({ length: N - 1 }, (_, i) => Math.round(z(i + 2)) - Math.round(z(i + 1)));
};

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
