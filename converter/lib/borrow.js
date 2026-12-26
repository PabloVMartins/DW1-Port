// Everyday animations borrowed from an original species with an equivalent skeleton, corrected for the new body.
import * as A from "./anim.js";
import { ik } from "./fix.js";
import { sample } from "./own.js";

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
const lowest = (M, W, bones) => { let y = -1e9; for (const b of bones) for (const p of M.V[b]) y = Math.max(y, ap(W[b].M, p)[1] + W[b].t[1]); return y; };
const others = (M, skip) => M.V.map((_, b) => b).filter((b) => b && !skip.includes(b));
const spread = (a, n) => a.map((_, f) => { let t = 0, w = 0; for (let q = -n; q <= n; q++) { const k = n + 1 - Math.abs(q); t += k * a[Math.max(0, Math.min(a.length - 1, f + q))]; w += k; } return t / w; });

// frames of an original animation at the times given by keys [frame here, frame in the original]; the body stays in place
export function cut(m, clip, N, keys) {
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
export const steps = (N, keys) => {
  const z = (f) => { let i = 0; while (i < keys.length - 2 && f > keys[i + 1][0]) i++; const [a, x] = keys[i], [b, y] = keys[i + 1]; return x + (y - x) * Math.max(0, Math.min(1, (f - a) / (b - a))); };
  return Array.from({ length: N - 1 }, (_, i) => Math.round(z(i + 2)) - Math.round(z(i + 1)));
};

// map: bone of the other species for each bone; size: of the new one compared to it; tail, head, arms, legs: bones of the
// new one; hisLoose: head and tail of the other one, that do not count as touching the ground
export function fitter({ map, size, tail, head, arms, legs, hisLoose }) {
  // What touches the ground is the body, as in the other species: the horns and the tail of this one are longer or lower, and the
  // body would stand or lie in the air on top of them.
  function ground(M, c, G, g, skip) {
    const o = copy(c), mine = others(M, [...tail, ...head, ...skip]), his = others(G, hisLoose), d = [];
    for (let f = 1; f <= c.N; f++) d.push(Math.min(8, size * lowest(G, A.world(G, g.r[f], g.l[f]), his)) - lowest(M, A.world(M, c.r[f], c.l[f]), mine));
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
  // Animations on the spot: the hips go up and down as much as in the other species (`down`: how much of the way down), and the legs
  // follow with the feet where they are.
  function hips(M, c, rest, G, g, g0, down) {
    const o = copy(c), at = (m, q, f, b) => A.world(m, q.r[f], q.l[f])[b].t[1], y0 = at(M, rest, 1, 1), h0 = at(G, g0, 1, map[0]);
    for (let f = 1; f <= c.N; f++) {
      const W = A.world(M, c.r[f], c.l[f]), d = size * (at(G, g, f, map[0]) - h0);
      o.l[f][1][1] += Math.round(y0 + (d > 0 ? d * down : d) - W[1].t[1] + 1e-6);
      for (const L of legs) ik(M, o, f, L, W[L[2]].t, W[L[2]].M);
    }
    return o;
  }
  // The arms are longer than the ones of the other species: when the body bends, the elbows bend too and the hands stay above the ground.
  function hands(M, c) {
    const o = copy(c);
    for (const L of arms) {
      const up = [];
      for (let f = 1; f <= c.N; f++) up.push(Math.max(0, lowest(M, A.world(M, c.r[f], c.l[f]), L.slice(1)) + 3));
      const wide = up.map((_, i) => Math.max(...[-1, 0, 1].map((q) => up[i + q] || 0)));
      spread(wide, 1).forEach((y, i) => {
        if (y < 0.5) return;
        const W = A.world(M, c.r[i + 1], c.l[i + 1]), t = W[L[2]].t;
        ik(M, o, i + 1, L, [t[0], t[1] - y, t[2]], W[L[2]].M);
      });
    }
    for (const p of c.loops) if (p.e <= c.N) for (const b of arms.flat()) o.r[p.e][b] = o.r[p.s][b].slice();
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
  // Walking: the hips and the ankles go where they go in the other species, and each foot leans only until its claws touch
  // the ground (those of the other one go through it).
  function stride(M, c, rest, G, g, g0, narrow = 1) {
    const o = copy(c), at = (m, q, f) => A.world(m, q.r[f], q.l[f]), R0 = at(M, rest, 1), H0 = at(G, g0, 1), his = (b) => map[b - 1];
    const back = legs.reduce((t, L) => t + R0[L[2]].t[2] - R0[1].t[2] - size * (H0[his(L[2])].t[2] - H0[map[0]].t[2]), 0) / legs.length;
    for (let f = 1; f <= c.N; f++) {
      const W = at(M, c, f), H = at(G, g, f), hip = H[map[0]].t;
      o.l[f][1][1] += Math.round(R0[1].t[1] + size * (hip[1] - H0[map[0]].t[1]) - W[1].t[1] + 1e-6);
      for (const L of legs) {
        const a = L[2], h = H[his(a)].t, floor = lowest(M, R0, [a]);
        const t = [W[1].t[0] + (R0[a].t[0] - R0[1].t[0]) * narrow, R0[a].t[1] + size * (h[1] - H0[his(a)].t[1]), W[1].t[2] + back + size * (h[2] - hip[2])];
        const under = (Q) => Math.max(...M.V[a].map((p) => ap(Q, p)[1])) + t[1] - floor;
        // the foot only leans forward and back: it points where it points when standing
        const D = ap(A.mul(W[a].M, A.tr(R0[a].M)), [0, 0, -1]), lean = Math.atan2(D[1], -D[2]);
        const at2 = (k) => { const x = lean * k; return A.mul([1, 0, 0, 0, Math.cos(x), -Math.sin(x), 0, Math.sin(x), Math.cos(x)], R0[a].M); };
        let k = 1, Q = at2(1);
        while (k > 0.01 && under(Q) > 0) Q = at2(k = Math.max(0, k - 0.05));
        t[1] -= Math.max(0, under(Q));
        ik(M, o, f, L, t, Q);
      }
    }
    return o;
  }
  return { stride, ground, clear, hips, hands, waist, join };
}
