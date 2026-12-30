// Everyday animations borrowed from an original species with an equivalent skeleton, corrected for the new body.
import * as A from "./anim.js";
import { ik } from "./fix.js";
import { sample } from "./own.js";

const copy = (c) => ({ ...c, bytes: undefined, r: c.r.map((f) => f.map((x) => x.slice())), l: c.l.map((f) => f.map((x) => x.slice())) });
const smooth = (k) => k <= 0 ? 0 : k >= 1 ? 1 : k * k * (3 - 2 * k);
export const slerp = (a, b, k, prev) => {
  const p = A.quat(a);
  let q = A.quat(b);
  if (p.reduce((s, x, i) => s + x * q[i], 0) < 0) q = q.map((x) => -x);
  const r = p.map((x, i) => x + (q[i] - x) * k), l = Math.hypot(...r);
  return A.angles(A.qm(r.map((x) => x / l)), prev, 1e-6);
};
const ap = A.ap, points = (M, W, bones) => { const o = []; for (const b of bones) for (const p of M.V[b]) { const q = ap(W[b].M, p), t = W[b].t; q[0] += t[0]; q[1] += t[1]; q[2] += t[2]; o.push(q); } return o; };
const lowest = (M, W, bones) => { let y = -1e9; for (const b of bones) { const m = W[b].M, t = W[b].t[1]; for (const p of M.V[b]) y = Math.max(y, m[3] * p[0] + m[4] * p[1] + m[5] * p[2] + t); } return y; };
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
  // `place`: where the joint is for each rotation, when it is not fixed (see `belt`)
  function clear(M, c, joint, bones, most, low = 8, place = null) {
    const o = copy(c), turned = (f, a) => {
      const W = A.world(M, c.r[f], c.l[f]), x = [W[1].M[0], W[1].M[3], W[1].M[6]], s = Math.sin(a / 2), q = [x[0] * s, x[1] * s, x[2] * s, Math.cos(a / 2)];
      return A.mul(A.tr(W[M.par[joint]].M), A.mul(A.qm(q), W[joint].M));
    }, deep = (f, a) => { const r = c.r[f].slice(); r[joint] = A.angles(turned(f, a), c.r[f][joint], 1e-6); let l = c.l[f]; if (place) { l = l.slice(); l[joint] = place(r[joint]); } return lowest(M, A.world(M, r, l), bones); };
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
    return place ? pin(o, place, joint) : o;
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
  // The same for a chest that turns around a point far from the waist: `at` (seen from the hips, in the pose `rest`) is the middle of
  // the waist and stays there, `edge` is how far its border is, `sink` how much the chest goes into the hips when it leans.
  // Gives the place of the chest for a rotation of it, which `clear` also needs.
  function belt(rest, { at, edge, sink }) {
    const R0 = A.tr(A.rot(rest.r[1][2])), l0 = rest.l[1][2];
    return (r) => {
      const R = A.mul(A.rot(r), R0), t = ap(R, [0, -1, 0]), n = Math.hypot(t[0], t[2]);
      const p = [at[0] - edge * t[0] / (n + 0.06), at[1], at[2] - edge * t[2] / (n + 0.06)], q = ap(R, p.map((x, i) => x - l0[i]));
      return p.map((x, i) => Math.round(x - q[i] + (i === 1 ? sink * Math.min(1, n / 0.3) : 0) + 1e-6));
    };
  }
  function pin(c, place, joint = 2) {
    const o = copy(c);
    for (let f = 1; f <= c.N; f++) o.l[f][joint] = place(c.r[f][joint]);
    return o;
  }
  // The feet are on the ground whenever the ones of the other species are, and as far above it as them when they are not.
  function plant(M, c, rest, G, g, g0) {
    const o = copy(c), W0 = A.world(M, rest.r[1], rest.l[1]), H0 = A.world(G, g0.r[1], g0.l[1]);
    for (const L of legs) {
      const a = L[2], h = map[a - 1], floor = lowest(M, W0, [a]), his = lowest(G, H0, [h]);
      for (let f = 1; f <= c.N; f++) {
        const up = Math.min(0, size * (lowest(G, A.world(G, g.r[f], g.l[f]), [h]) - his)), W = A.world(M, o.r[f], o.l[f]);
        const y = floor + up * smooth((-up - 6) / 10) - lowest(M, W, [a]), t = W[a].t;
        if (Math.abs(y) > 0.5) ik(M, o, f, L, [t[0], t[1] + y, t[2]], W[a].M);
      }
    }
    for (const p of c.loops) if (p.e <= c.N) for (const b of legs.flat()) o.r[p.e][b] = o.r[p.s][b].slice();
    return o;
  }
  // A hand that hangs low goes towards the place where it is in the pose `rest`, seen from the hips (`k`: how much of the way).
  // From `high` up it is left alone, so that the gestures stay, and so it is when the feet leave the ground.
  function hang(M, c, rest, L, k, high) {
    const o = copy(c), W0 = A.world(M, rest.r[1], rest.l[1]), a = L[2], home = W0[a].t.map((x, i) => x - W0[1].t[i]), turn = A.angles(W0[a].M, [0, 0, 0], 1e-6), feet = legs.map((g) => g[2]), floor = lowest(M, W0, feet);
    for (let f = 1; f <= c.N; f++) {
      const W = A.world(M, c.r[f], c.l[f]), t = W[a].t, up = floor - lowest(M, W, feet), w = k * smooth((t[1] - high) / 60) * smooth(1.5 - up / 40);
      if (w < 0.01) continue;
      const to = [W[1].t[0] + home[0], W0[a].t[1], W[1].t[2] + home[2]], R = A.angles(W[a].M, turn, 1e-6);
      for (const b of L.slice(0, 2)) o.r[f][b] = slerp(c.r[f][b], rest.r[1][b], w, c.r[f][b]);     // the elbow bends as at rest
      ik(M, o, f, L, t.map((x, i) => x + (to[i] - x) * w), A.rot(slerp(R, turn, w, turn)));
    }
    for (const p of c.loops) if (p.e <= c.N) for (const b of L) o.r[p.e][b] = o.r[p.s][b].slice();
    return o;
  }
  // How deep points are inside the legs, taken as a tube for each part; in the pose `rest` nothing touches (`L`: the arms that count).
  function inLegs(M, rest, L) {
    const dist = (p, a, b) => { const d = [b[0] - a[0], b[1] - a[1], b[2] - a[2]], q = [p[0] - a[0], p[1] - a[1], p[2] - a[2]], k = Math.max(0, Math.min(1, (d[0] * q[0] + d[1] * q[1] + d[2] * q[2]) / (d[0] * d[0] + d[1] * d[1] + d[2] * d[2] || 1))); return Math.hypot(q[0] - d[0] * k, q[1] - d[1] * k, q[2] - d[2] * k); };
    const W0 = A.world(M, rest.r[1], rest.l[1]), parts = legs.flatMap((g) => g.map((b, i) => {
      const far = i < 2 ? ap(A.tr(W0[b].M), W0[g[i + 1]].t.map((x, j) => x - W0[b].t[j])) : M.V[b].slice().sort((p, q) => Math.hypot(...q) - Math.hypot(...p)).slice(0, 4).reduce((s, p) => s.map((x, j) => x + p[j] / 5), [0, 0, 0]);
      const r = M.V[b].map((p) => dist(p, [0, 0, 0], far)).sort((x, y) => x - y);
      return { b, far, r: r[Math.floor(r.length * 0.7)] };
    }));
    const ends = (W, p) => [W[p.b].t, ap(W[p.b].M, p.far).map((x, i) => x + W[p.b].t[i])];
    for (const p of parts) { const [a, b] = ends(W0, p); for (const g of L) for (const q of points(M, W0, g.slice(1))) p.r = Math.min(p.r, dist(q, a, b)); }
    return (W, all) => { let y = 0; for (const p of parts) { const [a, b] = ends(W, p); for (const q of all) y = Math.max(y, p.r - dist(q, a, b)); } return y; };
  }
  // The same for the shell: `faces` are the triangles of a closed surface of the bone `b`, and the way out is along the axis z of it.
  function inShell(b, faces) {
    const F = [];
    for (const [p, r, s] of faces) {
      const area = (r[0] - p[0]) * (s[1] - p[1]) - (r[1] - p[1]) * (s[0] - p[0]), span = [0, 1].flatMap((i) => [Math.min(p[i], r[i], s[i]), Math.max(p[i], r[i], s[i])]);
      if (Math.abs(area) > 1) F.push([...p, ...r, ...s, area, ...span]);
    }
    const front = Math.min(...F.map((p) => Math.min(p[2], p[5], p[8])));
    return (W, all) => {
      let y = 0;
      const back = A.tr(W[b].M), t = W[b].t;
      for (const q of all) {
        const [x, v, z] = ap(back, [q[0] - t[0], q[1] - t[1], q[2] - t[2]]);
        if (z - front <= y) continue;       // cannot be deeper than the ones before
        let near = 1e9, far = -1e9;
        for (const p of F) {
          if (x < p[10] || x > p[11] || v < p[12] || v > p[13]) continue;
          const u = ((x - p[0]) * (p[7] - p[1]) - (v - p[1]) * (p[6] - p[0])) / p[9], w = ((p[3] - p[0]) * (v - p[1]) - (p[4] - p[1]) * (x - p[0])) / p[9];
          if (u < 0 || w < 0 || u + w > 1) continue;
          const h = p[2] + (p[5] - p[2]) * u + (p[8] - p[2]) * w;
          if (h < near) near = h;
          if (h > far) far = h;
        }
        if (z > near && z < far && z - near > y) y = z - near;
      }
      return y;
    };
  }
  // Turns a joint back towards the pose `rest`, only as much as needed to have the bones out of what `depth` measures (`place`: see `belt`)
  function unbend(M, c, rest, joint, bones, depth, place) {
    const o = copy(c), home = rest.r[1][joint], need = [0];
    const at = (f, k) => { const r = c.r[f].slice(), l = c.l[f].slice(); if (k) { r[joint] = slerp(r[joint], home, k, r[joint]); l[joint] = place(r[joint]); } return [r, l]; };
    for (let f = 1; f <= c.N; f++) {
      let best = [0, 1e9];
      for (let k = 0; k <= 1; k += 0.125) {
        const W = A.world(M, ...at(f, k)), y = depth(W, points(M, W, bones));
        if (y < best[1] - 1) best = [k, y];
        if (y <= 3) break;
      }
      need.push(best[0]);
    }
    const wide = need.slice(1).map((_, i) => Math.max(...[-2, -1, 0, 1, 2].map((q) => need[i + 1 + q] || 0)));
    spread(wide, 2).forEach((k, i) => { if (k > 0.01) [o.r[i + 1], o.l[i + 1]] = at(i + 1, k); });
    return o;
  }
  // Moves the hand of the arm L the same way in the whole animation until the arm is out of what `depth` measures. `ways`: directions
  // to try (the first number points out of the body).
  function apart(M, c, rest, L, depth, ways, most) {
    const side = Math.sign(A.world(M, rest.r[1], rest.l[1])[L[2]].t[0]), arm = L.slice(1);
    const move = (o, f, w, s) => { const W = A.world(M, c.r[f], c.l[f]); ik(M, o, f, L, W[L[2]].t.map((x, i) => x + s * w[i] * (i ? 1 : side)), W[L[2]].M); };
    const now = []; for (let f = 1; f <= c.N; f++) { const W = A.world(M, c.r[f], c.l[f]); now.push(depth(W, points(M, W, arm))); }
    if (Math.max(...now) <= 3) return c;
    let best = null;
    for (const w of ways) {
      let deep = 0, long = 0;
      const need = now.map((d, i) => {
        if (d <= 3 || (best && deep * 6 + long >= best.bad)) return [0, d];       // nothing to do, or the other way is already better
        let r = [0, d];
        for (let s = 12; s <= most; s += 12) {
          const o = { r: { [i + 1]: c.r[i + 1].slice() }, l: c.l };
          move(o, i + 1, w, s);
          const W = A.world(M, o.r[i + 1], c.l[i + 1]), y = depth(W, points(M, W, arm));
          if (y < r[1]) r = [s, y];
          if (y <= 3) break;
        }
        deep = Math.max(deep, r[1]); long = Math.max(long, r[0]);
        return r;
      }), bad = Math.max(...need.map((x) => x[1])) * 6 + Math.max(...need.map((x) => x[0]));
      if (!best || bad < best.bad) best = { bad, w, need: need.map((x) => x[0]) };
    }
    const o = copy(c), wide = best.need.map((_, i) => Math.max(...[-2, -1, 0, 1, 2].map((q) => best.need[i + q] || 0)));
    spread(wide, 2).forEach((s, i) => { if (s > 0.5) move(o, i + 1, best.w, s); });
    for (const p of c.loops) if (p.e <= c.N) for (const b of L) o.r[p.e][b] = o.r[p.s][b].slice();
    return o;
  }
  // Brings the hand of the arm L to a place seen from the bone `from`, with the claws towards `claws` (the first number of both points
  // out of the body), over the first `inn` frames
  function guardWith(M, c, L, from, at, claws, inn) {
    const o = copy(c), a = L[2], mid = M.V[a].reduce((s, p) => s.map((x, i) => x + p[i]), [0, 0, 0]), n = Math.hypot(...mid), n2 = Math.hypot(...claws);
    for (let f = 1; f <= c.N; f++) {
      const W = A.world(M, c.r[f], c.l[f]), side = Math.sign(W[L[0]].t[0] - W[from].t[0]), out = (v) => [v[0] * side, v[1], v[2]], w = smooth(f / inn);
      const p = ap(W[a].M, mid).map((x) => x / n), q = out(claws).map((x) => x / n2), to = out(at).map((x, i) => x + W[from].t[i]);
      // the shortest turn from one direction to the other
      const h = [p[1] * q[2] - p[2] * q[1], p[2] * q[0] - p[0] * q[2], p[0] * q[1] - p[1] * q[0]], s = Math.hypot(...h) || 1, k = Math.atan2(s, p[0] * q[0] + p[1] * q[1] + p[2] * q[2]) * w / 2;
      ik(M, o, f, L, W[a].t.map((x, i) => x + (to[i] - x) * w), A.mul(A.qm([...h.map((x) => x / s * Math.sin(k)), Math.cos(k)]), W[a].M));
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
  // from the pose of frame `a` straight to the one of frame `b`, on the ground: takes out what the animation does between them
  function direct(M, c, a, b) {
    const o = copy(c), low = (f) => A.low(M, A.world(M, c.r[f], c.l[f])), ya = low(a), yb = low(b);
    for (let f = a + 1; f < b; f++) {
      const k = smooth((f - a) / (b - a));
      for (let i = 1; i < M.n; i++) {
        o.r[f][i] = slerp(c.r[a][i], c.r[b][i], k, o.r[f - 1][i]);
        o.l[f][i] = c.l[a][i].map((x, j) => Math.round(x + (c.l[b][i][j] - x) * k));
      }
      o.l[f][1][1] += Math.round(ya + (yb - ya) * k - A.low(M, A.world(M, o.r[f], o.l[f])) + 1e-6);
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
  return { stride, ground, clear, hips, hands, waist, belt, pin, plant, hang, inLegs, inShell, unbend, apart, guardWith, join, direct };
}
