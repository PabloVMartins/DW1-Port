// Repairs animations: feet that stay on the ground, arms out of the body, loops without a jump, tail above the ground.
import * as A from "./anim.js";
const K = 2048 / 180, sub = (a, b) => a.map((x, i) => x - b[i]), add = (a, b) => a.map((x, i) => x + b[i]), dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2], cr = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]], len = (a) => Math.hypot(...a), nrm = (a) => {
  const l = len(a) || 1;
  return a.map((x) => x / l);
}, ap = (m, v) => [0, 3, 6].map((i) => m[i] * v[0] + m[i + 1] * v[1] + m[i + 2] * v[2]);
const about = (u, a) => {
  const [x, y, z] = u, c = Math.cos(a), s = Math.sin(a), t = 1 - c;
  return [t * x * x + c, t * x * y - s * z, t * x * z + s * y, t * x * y + s * z, t * y * y + c, t * y * z - s * x, t * x * z - s * y, t * y * z + s * x, t * z * z + c];
};
const align = (a, b, k = 1) => {
  a = nrm(a);
  b = nrm(b);
  const v = cr(a, b), s = len(v), g = Math.atan2(s, dot(a, b));
  return s < 1e-6 ? [1, 0, 0, 0, 1, 0, 0, 0, 1] : about(nrm(v), g * k);
};
const ARMS = [[5, 6, 7], [8, 9, 10]], LEGS = [[14, 15, 16], [17, 18, 19]];
const setW = (M, c, f, b, R) => {
  let P = [1, 0, 0, 0, 1, 0, 0, 0, 1];
  const up = [];
  for (let q = M.par[b]; q > 0; q = M.par[q]) up.unshift(q);
  for (const q of up) P = A.mul(P, A.rot(c.r[f][q]));
  c.r[f][b] = A.angles(A.mul(A.tr(P), R), c.r[f][b]);
};
const uniq = (L) => [...new Map(L.map((p) => [p.join(), p])).values()];
function ik(M, c, f, [h, k, a], T, R) {
  let W = A.world(M, c.r[f], c.l[f]);
  const H = W[h].t, l1 = len(sub(W[k].t, H)), l2 = len(sub(W[a].t, W[k].t)), need = len(sub(T, H)), d = Math.max(Math.abs(l1 - l2) + 3, Math.min(l1 + l2 - 1.5, need));
  const u = nrm(sub(W[k].t, H)), v = nrm(sub(W[a].t, W[k].t));
  let ax = cr(u, v);
  if (len(ax) < 0.05) ax = [1, 0, 0];
  ax = nrm(ax);
  const now = Math.atan2(dot(cr(u, v), ax), dot(u, v)), want = Math.acos(Math.max(-1, Math.min(1, (d * d - l1 * l1 - l2 * l2) / (2 * l1 * l2))));
  setW(M, c, f, k, A.mul(about(ax, want - now), W[k].M));
  W = A.world(M, c.r[f], c.l[f]);
  setW(M, c, f, h, A.mul(align(sub(W[a].t, H), sub(T, H)), W[h].M));
  setW(M, c, f, a, R);
  return Math.max(0, need - (l1 + l2 - 1.5));
}
function feet(M, c, { rest, plant = true, slow = 9, lift = 0, floor = 1, hop = null, near = -7, base = 0, jump = false } = {}) {
  const o = { ...c, bytes: void 0, r: c.r.map((f) => f.map((x) => x.slice())), l: c.l.map((f) => f.map((x) => x.slice())) }, W = [];
  if (hop) c = { ...c, l: c.l.map((q, f) => q.map((x, b) => b === 1 ? [x[0] - hop.sway * Math.cos(2 * Math.PI * (f - 1) / (c.N - 1)), x[1], x[2]] : x)) }, o.l = c.l.map((f) => f.map((x) => x.map(Math.round)));
  for (let f = 1; f <= c.N; f++) W[f] = A.world(M, c.r[f], c.l[f]);
  const W0 = A.world(M, rest.r[1], rest.l[1]), lp = c.loops.find((p) => p.c === 255 || !p.c), goal = [];
  (M.legs || LEGS).forEach((L, g) => {
    const a = L[2], V = uniq(M.V[a]), n0 = ap(A.tr(W0[a].M), [0, 1, 0]), at = (f) => {
      const b = c.l[f][0];
      return add(W[f][a].t, b);
    }, lowOf = (R, y) => Math.max(...V.map((p) => R[3] * p[0] + R[4] * p[1] + R[5] * p[2] + y)), info = [];
    for (let f = 1; f <= c.N; f++) {
      const p = at(f), q = at(Math.min(c.N, f + 1)), z = at(Math.max(1, f - 1)), tilt = Math.acos(Math.max(-1, Math.min(1, ap(W[f][a].M, n0)[1]))) * 180 / Math.PI, y = lowOf(W[f][a].M, W[f][a].t[1]), sp = Math.min(Math.hypot(q[0] - p[0], q[2] - p[2]) || (f === c.N ? 1e9 : 0), Math.hypot(p[0] - z[0], p[2] - z[2]) || (f === 1 ? 1e9 : 0));
      info[f] = { p, y, sp: c.N < 2 ? 0 : sp, tilt };
    }
    if (hop) {
      const [s, n] = hop.win[g], T = c.N - 1, k = (f) => {
        const d = ((f - s) % T + T) % T;
        return d < n ? Math.sin(Math.PI * d / n) : 0;
      }, S = info.slice(1, c.N).filter((_, i) => !k(i + 1)), P = [0, 2].map((i) => S.reduce((t, q) => t + q.p[i], 0) / S.length), R = A.mul(align(ap(W[1][a].M, n0), [0, 1, 0]), W[1][a].M);
      goal[g] = [];
      for (let f = 1; f <= c.N; f++) {
        const q = k(f), Z = A.mul(about([1, 0, 0], 0.3 * q), R), y = W[f][a].t[1];
        goal[g][f] = { T: [P[0] + (g ? -1 : 1) * hop.out * q, y + floor - hop.lift * q - lowOf(Z, y), P[1]], R: Z, w: 1 };
      }
      return;
    }
    const on = (f) => plant && info[f].y > near && info[f].tilt < 32 && info[f].sp < slow, iv = [];
    for (let f = 1; f <= c.N; f++) if (on(f)) {
      const s = f;
      while (f < c.N && (on(f + 1) || f + 2 <= c.N && on(f + 2))) f++;
      if (f - s >= 2) iv.push([s, f]);
    }
    for (const v of iv) {
      const [s, e] = v, m = s === 1 ? 1 : e === c.N ? c.N : s + e >> 1, x = [0, 2].map((i) => {
        if (m === 1 || m === c.N) return info[m].p[i];
        let t = 0;
        for (let f = s; f <= e; f++) t += info[f].p[i];
        return t / (e - s + 1);
      }), R = A.mul(align(ap(W[m][a].M, n0), [0, 1, 0]), W[m][a].M);
      v.push(x, R);
    }
    if (lp && iv.length > 1 && iv[0][0] <= lp.s && iv.at(-1)[1] >= lp.e) {
      iv.at(-1)[2] = iv[0][2];
      iv.at(-1)[3] = iv[0][3];
    }
    goal[g] = [];
    for (let f = 1; f <= c.N; f++) {
      const v = iv.find((v2) => f >= v2[0] && f <= v2[1]), pr = iv.filter((v2) => v2[1] < f).at(-1), nx = iv.find((v2) => v2[0] > f), off = (v2, q) => [v2[2][0] - info[q].p[0], v2[2][1] - info[q].p[2]];
      let R = W[f][a].M, d = [0, 0], w = 0;
      if (v) {
        d = off(v, f);
        R = v[3];
        w = 1;
      } else {
        const A1 = pr && off(pr, pr[1]), B1 = nx && off(nx, nx[0]), k = pr && nx ? (f - pr[1]) / (nx[0] - pr[1]) : 0;
        if (pr && nx) d = [0, 1].map((i) => A1[i] + (B1[i] - A1[i]) * k);
        else if (pr) d = A1.map((x) => x * Math.max(0, 1 - (f - pr[1]) / 6));
        else if (nx) d = B1.map((x) => x * Math.max(0, 1 - (nx[0] - f) / 6));
        for (const [q, e] of [[pr, pr && f - pr[1]], [nx, nx && nx[0] - f]]) if (q && e < 3) R = A.mul(align(ap(R, n0), [0, 1, 0], 1 - e / 3), R);
      }
      let y = W[f][a].t[1] - base;
      const lo = lowOf(R, y), air = v ? 0 : lift && info[f].y > -8 ? Math.min(lift, info[f].sp * 0.45) : 0;
      if (v) y += floor - lo;
      else if (lo > floor - air) y += floor - air - lo;
      const b = c.l[f][0];
      goal[g][f] = { T: [info[f].p[0] + d[0] - b[0], y, info[f].p[2] + d[1] - b[2]], R, w };
    }
  });
  for (const p of c.loops) if (p !== lp) (M.legs || LEGS).forEach((L, g) => {
    const S = goal[g][p.s], E = goal[g][p.e], d = sub(S.T, E.T);
    goal[g][p.e] = { ...S };
    for (const q of [-3, -2, -1, 1, 2, 3]) {
      const f = p.e + q, k = 1 - Math.abs(q) / 4, G = goal[g][f];
      if (!G || f <= p.s) continue;
      let T = add(G.T, d.map((x) => x * k));
      const lo = Math.max(...M.V[L[2]].map((v) => ap(G.R, v)[1])) + T[1];
      if (lo > floor) T[1] += floor - lo;
      goal[g][f] = { ...G, T };
    }
  });
  const miss = [];
  for (let f = 1; f <= c.N; f++) {
    let m = 0;
    (M.legs || LEGS).forEach((L, g) => {
      const q = goal[g][f], H = W[f][L[0]].t, r = len(c.l[f][L[1]]) + len(c.l[f][L[2]]) - 2, dx = Math.hypot(q.T[0] - H[0], q.T[2] - H[2]), dy = q.T[1] - H[1];
      if (q.w && Math.hypot(dx, dy) > r && dx < r) m = Math.max(m, dy - Math.sqrt(r * r - dx * dx));
    });
    miss[f] = Math.min(m, 40);
  }
  if (jump) for (let f = 1; f <= c.N; f++) {
    (M.legs || LEGS).forEach((L, g) => {
      goal[g][f].T[1] -= miss[f];
    });
    miss[f] = 0;
  }
  for (let f = 1; f <= c.N; f++) {
    let m = 0, w = 0;
    for (let q = -2; q <= 2; q++) {
      const z = miss[Math.max(1, Math.min(c.N, f + q))], k = 3 - Math.abs(q);
      m += z * k;
      w += k;
    }
    o.l[f][1][1] += Math.round(f === 1 || f === c.N ? miss[f] : m / w);
    (M.legs || LEGS).forEach((L, g) => ik(M, o, f, L, goal[g][f].T, goal[g][f].R));
  }
  if (lp) for (let b = 1; b < M.n; b++) {
    o.r[lp.e][b] = o.r[lp.s][b].slice();
    o.l[lp.e][b] = o.l[lp.s][b].slice();
  }
  return o;
}
const DIR = [[0.31, 0.12, 0.94], [-0.71, 0.2, 0.67], [0.2, -0.93, 0.31]].map(nrm);
function solid(T) {
  const L = T.map((t) => {
    const e = sub(t[1], t[0]), g = sub(t[2], t[0]);
    return { o: t[0], e, g, d: DIR.map((d) => {
      const h = cr(d, g), a = dot(e, h);
      return { h, a };
    }) };
  }), P = T.flat(), lo = [0, 1, 2].map((i) => Math.min(...P.map((p) => p[i]))), hi = [0, 1, 2].map((i) => Math.max(...P.map((p) => p[i])));
  return (p) => {
    for (let i = 0; i < 3; i++) if (p[i] < lo[i] || p[i] > hi[i]) return false;
    let n = 0;
    for (let j = 0; j < 3; j++) {
      let c = 0;
      for (const t of L) {
        const { h, a } = t.d[j];
        if (a < 1e-9 && a > -1e-9) continue;
        const s = sub(p, t.o), u = dot(s, h) / a;
        if (u < 0 || u > 1) continue;
        const q = cr(s, t.e), v = dot(DIR[j], q) / a;
        if (v >= 0 && u + v <= 1 && dot(t.g, q) / a > 0) c ^= 1;
      }
      n += c;
    }
    return n >= 2;
  };
}
function arms(M, c, tris, { step = 1, max = 48, free = [], known = null, found = null } = {}) {
  const o = { ...c, bytes: void 0, r: c.r.map((f) => f.map((x) => x.slice())), l: c.l }, lp = c.loops.find((p) => p.c === 255 || !p.c), F = [];
  for (let f = 1; f <= c.N; f += step) F.push(f);
  if (F.at(-1) !== c.N) F.push(c.N);
  let bad0 = 0, bad1 = 0;
  const C = [];
  for (let x = -40; x <= 40; x += 10) for (let z = -10; z <= max; z += 6) for (const e of [0, -20, 20]) C.push([x, z, e]);
  const cost = C.map(([x, z, e]) => Math.abs(x) * 0.9 + Math.abs(z) + Math.abs(e) * 0.7), zero = C.findIndex((q) => !q[0] && q[1] === 2 && !q[2]);
  C[zero] = [0, 0, 0];
  cost[zero] = 0;
  ARMS.forEach(([s, e, h], side) => {
    const sg = side ? 1 : -1, V = [[e, uniq(M.V[e])], [h, uniq(M.V[h])]].map(([b, L]) => [b, L.filter((_, i) => b === h || i % 2 === 0)]), B = [];
    let path = known?.[side];
    if (!path) {
      for (const f of F) {
        const W = A.world(M, o.r[f], o.l[f]), S = [[1, 2], [3], [4], [14, 15, 16], [17, 18, 19], ARMS[1 - side].slice(1)].filter((g) => !g.some((b) => free.includes(b))).map((g) => solid(g.flatMap((b) => (tris[b] || []).map((t) => t.map((p) => add(ap(W[b].M, p), W[b].t)))))), tors = W[M.par[s]].M;
        const pen = (q) => {
          const R = A.mul(A.mul(tors, A.mul(A.rot([0, 0, sg * q[1] * K]), A.rot([q[0] * K, 0, 0]))), A.mul(A.tr(tors), W[s].M)), E = add(ap(R, c.l[f][e]), W[s].t), Re = A.mul(A.mul(R, A.rot(o.r[f][e])), A.rot([q[2] * K, 0, 0])), Hh = add(ap(Re, c.l[f][h]), E), Rh = A.mul(Re, A.rot(o.r[f][h]));
          let n2 = 0;
          for (const [b, L] of V) for (const p of L) {
            const x = add(ap(b === e ? Re : Rh, p), b === e ? E : Hh);
            if (x[1] > 4 && W[1].t[1] < -40) n2++;
            for (const t of S) if (t(x)) {
              n2++;
              break;
            }
          }
          return n2;
        };
        B.push(C.map((q, i) => pen(q)));
      }
      const n = C.length, D = B.map(() => new Float64Array(n)), Q = B.map(() => new Int16Array(n)), base = B.map((b) => b[zero]);
      bad0 = Math.max(bad0, ...base);
      const loc = (i, j2) => {
        const x = B[i][j2];
        return (x > 1 ? x * 14 : 0) + cost[j2];
      }, dst = C.map((a) => C.map((b) => {
        const d = Math.abs(a[0] - b[0]) + Math.abs(a[1] - b[1]) + Math.abs(a[2] - b[2]) * 0.7;
        return d * d * 0.12 / step;
      }));
      for (let j2 = 0; j2 < n; j2++) D[0][j2] = loc(0, j2);
      for (let i = 1; i < B.length; i++) for (let j2 = 0; j2 < n; j2++) {
        let m = 1e18, k = 0;
        for (let q = 0; q < n; q++) {
          const x = D[i - 1][q] + dst[q][j2];
          if (x < m) {
            m = x;
            k = q;
          }
        }
        D[i][j2] = m + loc(i, j2);
        Q[i][j2] = k;
      }
      let j = 0;
      for (let q = 0; q < n; q++) if (D.at(-1)[q] < D.at(-1)[j]) j = q;
      const best = [];
      for (let i = B.length - 1; i >= 0; i--) {
        best[i] = j;
        j = Q[i][j];
      }
      bad1 = Math.max(bad1, ...best.map((j2, i) => B[i][j2]));
      path = best;
    }
    if (found) found[side] = path;
    const val = (f) => {
      let i = F.findIndex((x) => x >= f);
      if (F[i] === f || !i) return C[path[i]];
      const k = (f - F[i - 1]) / (F[i] - F[i - 1]);
      return C[path[i - 1]].map((x, q) => x + (C[path[i]][q] - x) * k);
    }, sm = (f) => {
      let t = [0, 0, 0], w = 0;
      for (let q = -2; q <= 2; q++) {
        let g = f + q;
        if (lp && f >= lp.s && f <= lp.e) {
          const T = lp.e - lp.s;
          g = lp.s + ((g - lp.s) % T + T) % T;
        }
        g = Math.max(1, Math.min(c.N, g));
        const k = [1, 3, 4, 3, 1][q + 2], v = val(g);
        t = t.map((x, i) => x + v[i] * k);
        w += k;
      }
      return t.map((x) => x / w);
    };
    if (path.some((j) => j !== zero)) for (let f = 1; f <= c.N; f++) {
      const [x, z, el] = sm(f), P = A.world(M, o.r[f], o.l[f]), T = P[M.par[s]].M;
      setW(M, o, f, s, A.mul(A.mul(T, A.mul(A.rot([0, 0, sg * z * K]), A.rot([x * K, 0, 0]))), A.mul(A.tr(T), P[s].M)));
      if (el) o.r[f][e] = A.angles(A.mul(A.rot(o.r[f][e]), A.rot([el * K, 0, 0])), o.r[f][e]);
    }
  });
  if (lp) for (const b of ARMS.flat()) o.r[lp.e][b] = o.r[lp.s][b].slice();
  return [o, bad0, bad1];
}
function loops(M, c) {
  for (const p of c.loops) for (let b = 1; b < M.n; b++) {
    const dr = c.r[p.e][b].map((x, i) => ((c.r[p.s][b][i] - x + 2048) % 4096 + 4096) % 4096 - 2048), dl = c.l[p.e][b].map((x, i) => c.l[p.s][b][i] - x);
    if (![...dr, ...dl].some((x) => x)) continue;
    const T = Math.min(4, p.e - p.s);
    for (let q = -T + 1; q < 4; q++) {
      const f = p.e + q, k = 1 - Math.abs(q) / (q < 0 ? T : 4);
      if (f > c.N || f <= p.s || k <= 0) continue;
      c.r[f][b] = c.r[f][b].map((x, i) => x + Math.round(dr[i] * k));
      c.l[f][b] = c.l[f][b].map((x, i) => x + Math.round(dl[i] * k));
    }
  }
  return c;
}
function tail(M, c, T = [11, 12, 13]) {
  const N = { ...M, V: M.V.map((v, b) => T.includes(b) ? [] : v) }, o = { ...c, bytes: void 0, r: c.r.map((f) => f.map((x) => x.slice())), l: c.l.map((f) => f.map((x) => x.slice())) }, d = [];
  for (let f = 1; f <= c.N; f++) {
    const W = A.world(M, c.r[f], c.l[f]);
    d[f] = Math.max(0, A.low(M, W) - A.low(N, W));
  }
  for (let f = 1; f <= c.N; f++) {
    let m = 0, w = 0;
    for (let q = -2; q <= 2; q++) {
      const k2 = 3 - Math.abs(q);
      m += k2 * d[Math.max(1, Math.min(c.N, f + q))];
      w += k2;
    }
    m = Math.round(f === 1 || f === c.N ? d[f] : m / w);
    if (!m) continue;
    const y = A.low(M, A.world(M, c.r[f], c.l[f])) + 1;
    o.l[f][1][1] += m;
    const tip = () => {
      const W = A.world(M, o.r[f], o.l[f]);
      let g2 = -1e9;
      for (const b of T) for (const p of M.V[b]) g2 = Math.max(g2, ap(W[b].M, p)[1] + W[b].t[1]);
      return g2;
    }, turn = (a) => {
      const W = A.world(M, o.r[f], o.l[f]);
      setW(M, o, f, T[0], A.mul(about([W[1].M[0], W[1].M[3], W[1].M[6]], a * Math.PI / 180), W[T[0]].M));
    };
    let g = tip(), k = 3;
    turn(3);
    if (tip() > g) {
      turn(-6);
      k = -3;
    }
    for (let a = 0; a < 80 && tip() > y; a += 3) turn(k);
  }
  return o;
}
function still(M, c, touch = 6) {
  const o = { ...c, bytes: void 0, r: c.r.map((f) => f.map((x) => x.slice())), l: c.l }, T = c.N - 1, W = [];
  for (let f = 1; f <= c.N; f++) W[f] = A.world(M, c.r[f], c.l[f]);
  const at = (f) => (f % T + T) % T + 1;
  for (const L of M.legs || LEGS) {
    const a = L[2], V = uniq(M.V[a]), y = (f) => Math.max(...V.map((p) => ap(W[f][a].M, p)[1])) + W[f][a].t[1], Y = Array.from({ length: T }, (_, i) => y(i + 1)), top = Math.max(...Y), on = Y.map((v) => v > top - touch);
    let s = 0;
    while (s < T && !(on[s] && !on[(s + T - 1) % T])) s++;
    const iv = [];
    for (let i = 0; i < T; ) {
      const f = (s + i) % T;
      if (!on[f]) {
        i++;
        continue;
      }
      let n = 0;
      while (n + i < T && on[(s + i + n) % T]) n++;
      const P = [0, 2].map((k) => {
        let t = 0;
        for (let q = 0; q < n; q++) t += W[at(s + i + q)][a].t[k];
        return t / n;
      });
      iv.push([s + i, n, P]);
      i += n;
    }
    if (!iv.length) continue;
    if (iv.length > 1) {
      const m = [0, 1].map((k) => iv.reduce((t, v) => t + v[2][k] * v[1], 0) / iv.reduce((t, v) => t + v[1], 0));
      iv.forEach((v) => {
        if (v[1] < 3) v[2] = m;
      });
    }
    const d = (f) => {
      const g = f - 1, off = (v, q) => v[2].map((x, k2) => x - W[at(q)][a].t[k2 * 2]);
      for (const v of iv) for (const z of [0, T]) if (g + z >= v[0] && g + z < v[0] + v[1]) return off(v, g);
      let pr = null, nx = null, dp = 1e9, dn = 1e9;
      for (const v of iv) {
        const e = v[0] + v[1] - 1, q = ((g - e) % T + T) % T, w = ((v[0] - g) % T + T) % T;
        if (q < dp) {
          dp = q;
          pr = [v, e];
        }
        if (w < dn) {
          dn = w;
          nx = [v, v[0]];
        }
      }
      const A1 = off(...pr), B1 = off(...nx), k = ease(dp / (dp + dn));
      return A1.map((x, i) => x + (B1[i] - x) * k);
    };
    for (let f = 1; f <= c.N; f++) {
      const [x, z] = d(f), t = W[f][a].t;
      ik(M, o, f, L, [t[0] + x, t[1], t[2] + z], W[f][a].M);
    }
  }
  for (let b = 1; b < M.n; b++) o.r[c.N][b] = o.r[1][b].slice();
  return o;
}
const ease = (x) => x * x * (3 - 2 * x);
export {
  ARMS,
  LEGS,
  arms,
  feet,
  ik,
  loops,
  still,
  tail
};
