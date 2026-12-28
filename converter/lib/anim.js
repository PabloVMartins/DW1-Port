// Reads, changes and writes the animations of an MMD, with the same arithmetic as the game and as care_anims.c.
const U = Math.PI / 2048, dv = (b) => new DataView(b.buffer, b.byteOffset, b.byteLength);
const rot = (r) => {
  const x = r[0] * U, y = r[1] * U, z = r[2] * U, sx = Math.sin(x), sy = Math.sin(y), sz = Math.sin(z), cx = Math.cos(x), cy = Math.cos(y), cz = Math.cos(z);
  return [cz * cy, -sz * cy, sy, sz * cx + cz * sy * sx, cz * cx - sz * sy * sx, -cy * sx, sz * sx - cz * sy * cx, cz * sx + sz * sy * cx, cy * cx];
};
// written out: the recipes call these two millions of times, in a slow interpreter
const mul = (a, b) => [
  a[0] * b[0] + a[1] * b[3] + a[2] * b[6], a[0] * b[1] + a[1] * b[4] + a[2] * b[7], a[0] * b[2] + a[1] * b[5] + a[2] * b[8],
  a[3] * b[0] + a[4] * b[3] + a[5] * b[6], a[3] * b[1] + a[4] * b[4] + a[5] * b[7], a[3] * b[2] + a[4] * b[5] + a[5] * b[8],
  a[6] * b[0] + a[7] * b[3] + a[8] * b[6], a[6] * b[1] + a[7] * b[4] + a[8] * b[7], a[6] * b[2] + a[7] * b[5] + a[8] * b[8]];
const tr = (a) => [a[0], a[3], a[6], a[1], a[4], a[7], a[2], a[5], a[8]];
const ap = (m, v) => [m[0] * v[0] + m[1] * v[1] + m[2] * v[2], m[3] * v[0] + m[4] * v[1] + m[5] * v[2], m[6] * v[0] + m[7] * v[1] + m[8] * v[2]];
const even = (x) => {
  const r = Math.round(x);
  return Math.abs(x % 1) === 0.5 && r % 2 ? r - 1 : r;
};
// nudge: a tiny value that decides the exact halves in the same way on every system
function angles(m, prev, nudge = 0) {
  const near = (a, p) => p + ((even(a / U + nudge) - p + 2048) % 4096 + 4096) % 4096 - 2048, s = Math.max(-1, Math.min(1, m[2])), y = Math.asin(s);
  let A;
  if (Math.abs(m[2]) > 0.9999) {
    const z = prev[2] * U;
    A = [[Math.atan2(m[7], m[4]) - Math.sign(s) * z, y, z]];
  } else {
    const x = Math.atan2(-m[5], m[8]), z = Math.atan2(-m[1], m[0]);
    A = [[x, y, z], [x + Math.PI, Math.PI - y, z + Math.PI]];
  }
  const C = A.map((a) => a.map((v, i) => near(v, prev[i]))), cost = (c) => c.reduce((t, v, i) => t + Math.abs(v - prev[i]), 0);
  return C.length > 1 && cost(C[1]) < cost(C[0]) ? C[1] : C[0];
}
const s16 = (x) => x << 16 >> 16;
function read(b, o, n) {
  const v = dv(b), o0 = o, g = () => {
    const x = v.getInt16(o, true);
    o += 2;
    return x;
  }, h = g(), N = h & 32767, sc = h & 32768, r = [], l = [], loops = [], sounds = [], tex = [];
  let R = Array.from({ length: n }, () => [0, 0, 0]), L = Array.from({ length: n }, () => [0, 0, 0]), at = 0, cnt = 0;
  for (let i = 1; i < n; i++) {
    if (sc) o += 6;
    R[i] = [g(), g(), g()];
    L[i] = [g(), g(), g()];
  }
  const mo = Array.from({ length: n * 6 }, () => ({ d: 0, sub: 0, re: 0, c: 0, s: 1 }));
  for (let f = 1; f <= N; f++) {
    if (f > 1) mo.forEach((m, k) => {
      let x = m.d;
      if (!m.d && !m.sub) return;
      if (m.sub && (m.c -= m.sub) <= 0) {
        m.c += m.re;
        x += m.s;
      }
      const T = k % 6 < 3 ? R : L, i = Math.floor(k / 6), j = k % 3;
      T[i][j] = s16(T[i][j] + x);
    });
    r[f] = R.map((x) => x.slice());
    l[f] = L.map((x) => x.slice());
    for (; ; ) {
      const w = v.getUint16(o, true), op = w >> 12;
      if (op === 1) {
        cnt = w & 255;
        o += 2;
        at = 1;
        continue;
      }
      if ((w & 4095) !== f) break;
      o += 2;
      if (op === 0) while (v.getInt16(o, true) < 0) {
        const c = g(), d = g(), i = c & 63;
        if (!d || i >= n) throw new Error("unknown instruction");
        for (let k = 0; k < 9; k++) if (c & 16384 >> k) {
          const x = g();
          if (k < 3) continue;
          const m = mo[i * 6 + k - 3];
          m.d = Math.trunc(x / d);
          m.sub = Math.abs(x % d);
          if (m.sub) {
            m.s = x < 0 ? -1 : 1;
            m.re = m.c = d;
          }
        }
      }
      else if (op === 2) {
        const s = g();
        if (at) loops.push({ s, e: f, c: cnt });
      } else if (op === 3) {
        tex.push({ f, b: [...b.subarray(o, o + 6)] });
        o += 6;
      } else if (op === 4) sounds.push({ f, s: g() & 65535 });
      else throw new Error("unknown instruction");
    }
  }
  while (v.getUint16(o, true)) o += 2;
  o += 2;
  return { N, r, l, loops, sounds, tex, sc: !!sc, bytes: b.slice(o0, o) };
}
function write(c, n) {
  const w = [], W = (x) => w.push(x & 255, x >> 8 & 255);
  W(c.N);
  for (let b = 1; b < n; b++) {
    c.r[1][b].forEach(W);
    c.l[1][b].forEach(W);
  }
  let was = null;
  for (let f = 1; f <= c.N; f++) {
    for (const p of c.loops) if (p.e === f) {
      W(8192 | f);
      W(p.s);
      was = null;
    }
    for (const p of c.loops) if (p.s === f) {
      W(4096 | p.c);
      was = null;
    }
    W(f);
    const now = [];
    for (let b = 0; b < n; b++) {
      const d = f < c.N ? [...c.r[f + 1][b].map((x, i) => ((x - c.r[f][b][i] + 2048) % 4096 + 4096) % 4096 - 2048), ...c.l[f + 1][b].map((x, i) => s16(x - c.l[f][b][i]))] : [0, 0, 0, 0, 0, 0];
      now.push(d);
      const k = [0, 1, 2, 3, 4, 5].filter((i) => !was || was[b][i] !== d[i]);
      if (!k.length) continue;
      W(k.reduce((h, i) => h | 2048 >> i, 32768 | b));
      W(1);
      k.forEach((i) => W(d[i]));
    }
    was = now;
    for (const t of c.tex) if (t.f === f) {
      W(12288 | f);
      w.push(...t.b);
    }
    for (const s of c.sounds) if (s.f === f) {
      W(16384 | f);
      W(s.s);
    }
  }
  W(0);
  while (w.length & 3) W(0);
  return Uint8Array.from(w);
}
function load(b, sk) {
  const v = dv(b), n = sk.length / 2, base = v.getUint32(4, true);
  let cnt = 1e9;
  const off = [];
  for (let i = 0; i < Math.min(cnt, 64); i++) {
    const x = v.getUint32(base + i * 4, true);
    off.push(x);
    if (x) cnt = Math.min(cnt, x / 4);
  }
  const tmd = v.getUint32(0, true), nobj = v.getUint32(tmd + 8, true), V = Array.from({ length: n }, (_, i) => {
    const q = sk[i * 2];
    if (q === 255 || q >= nobj) return [];
    const h = tmd + 12 + q * 28, a = tmd + 12 + v.getUint32(h, true), c = v.getUint32(h + 4, true);
    return Array.from({ length: c }, (_2, k) => [0, 2, 4].map((j) => v.getInt16(a + k * 8 + j, true)));
  });
  const M = { b, n, base, par: Array.from({ length: n }, (_, i) => sk[i * 2 + 1] === 255 ? 0 : sk[i * 2 + 1]), V, clips: {} };
  off.forEach((x, i) => {
    if (x) M.clips[i] = read(b, base + x, n);
  });
  return M;
}
function save(M, clips) {
  const ks = Object.keys(clips).map(Number).sort((a, b) => a - b), cnt = Math.max(...ks) + 1, tab = new Uint8Array(cnt * 4), T = dv(tab), out = [];
  let o = cnt * 4;
  for (const k of ks) {
    let y = clips[k].bytes || write(clips[k], M.n);
    if (y.length & 3) {
      const z = new Uint8Array(y.length + 3 & ~3);
      z.set(y);
      y = z;
    }
    T.setUint32(k * 4, o, true);
    out.push(y);
    o += y.length;
  }
  const r = new Uint8Array(M.base + o);
  r.set(M.b.subarray(0, M.base));
  r.set(tab, M.base);
  let p = M.base + tab.length;
  for (const y of out) {
    r.set(y, p);
    p += y.length;
  }
  return r;
}
function world(M, r, l) {
  const W = [{ M: [1, 0, 0, 0, 1, 0, 0, 0, 1], t: [0, 0, 0] }];
  for (let b = 1; b < M.n; b++) {
    const p = W[M.par[b]], t = ap(p.M, l[b]);
    t[0] += p.t[0]; t[1] += p.t[1]; t[2] += p.t[2];
    W[b] = { M: mul(p.M, rot(r[b])), t };
  }
  return W;
}
function low(M, W) {
  let y = -1e9;
  for (let b = 1; b < M.n; b++) {
    const m = W[b].M, t = W[b].t[1];
    for (const p of M.V[b]) {
      const q = m[3] * p[0] + m[4] * p[1] + m[5] * p[2] + t;
      if (q > y) y = q;
    }
  }
  return y;
}
function transfer(M, D, map, c, size) {
  const own = M.clips[0], st = D.clips[0], rr = own.r[1], rl = own.l[1], t0 = world(M, rr, rl), d0 = world(D, st.r[1], st.l[1]), lt = low(M, t0), ld = low(D, d0), len = own.N > 1 ? own.N - 1 : 1, first = {};
  let k = (lt - t0[1].t[1]) / (ld - d0[1].t[1]);
  if (size) k = size;                   // size of M compared to D, when the first bone is not in the same place in both
  if (!(k > 0.2 && k < 4)) k = 1;
  for (let b = 1; b < M.n; b++) if (map[b - 1] > 0 && !first[map[b - 1]]) first[map[b - 1]] = b;
  const o = { N: c.N, r: [], l: [], loops: c.loops.map((x) => ({ ...x })), sounds: c.sounds.map((x) => ({ ...x })), tex: [] };
  for (let f = 1; f <= c.N; f++) {
    const wd = world(D, c.r[f], c.l[f]), R = rr.map((x) => x.slice()), L = rl.map((x) => x.slice()), pv = f > 1 ? o.r[f - 1] : rr, W = [t0[0]];
    R[0] = c.r[f][0].slice();
    L[0] = c.l[f][0].map((x) => even(x * k));
    for (let b = 1; b < M.n; b++) {
      const q = map[b - 1], P = W[M.par[b]];
      if (q === -2) {
        const g = 1 + (f - 1) % len;
        R[b] = own.r[g][b].slice();
        L[b] = own.l[g][b].slice();
      } else if (q > 0) {
        R[b] = angles(mul(tr(P.M), mul(mul(wd[q].M, tr(d0[q].M)), t0[b].M)), pv[b]);
        if (first[q] === b) {
          const e = c.l[f][q].map((x, i) => (x - st.l[1][q][i]) * k);
          if (e.some((x) => x)) {
            const s = ap(tr(P.M), ap(wd[D.par[q]].M, e));
            L[b] = rl[b].map((x, i) => s16(x + even(s[i])));
          }
        }
      }
      W[b] = { M: mul(P.M, rot(R[b])), t: ap(P.M, L[b]).map((x, i) => x + P.t[i]) };
    }
    L[1][1] += even(lt + (low(D, wd) - ld) * k - low(M, W));
    o.r[f] = R;
    o.l[f] = L;
  }
  for (const p of o.loops) if (p.e <= o.N) {
    const z = [o.r[p.e][0], o.l[p.e][0]];
    o.r[p.e] = o.r[p.s].map((x) => x.slice());
    o.l[p.e] = o.l[p.s].map((x) => x.slice());
    o.r[p.e][0] = z[0];
    o.l[p.e][0] = z[1];
  }
  return o;
}
const empty = (e) => !e || !(e.len || (e.adv ?? 1) !== 1 || Object.values(e.bones || {}).some((b) => b.all?.some((x) => x) || b.keys?.some((k) => k.v.some((x) => x))));
const ease = (x) => x <= 0 ? 0 : x >= 1 ? 1 : x * x * (3 - 2 * x);
function offset(c, B, f) {
  const v = (B.all || [0, 0, 0, 0, 0, 0]).slice(), lp = c.loops.find((p) => p.c === 255 || !p.c);
  for (const k of B.keys || []) {
    let d = Math.abs(f - k.f);
    if (lp && f >= lp.s && f <= lp.e && k.f >= lp.s && k.f <= lp.e) {
      const T = lp.e - lp.s;
      d = Math.min(d, Math.abs(T - d));
    }
    const q = ease(1 - d / k.w);
    if (q) k.v.forEach((x, i) => v[i] += x * q);
  }
  return v;
}
const D2 = 2048 / 180;
function apply(M, c, e) {
  if (empty(e)) return c;
  let o = { ...c, bytes: void 0, r: c.r.map((f) => f.map((x) => x.slice())), l: c.l.map((f) => f.map((x) => x.slice())) };
  const list = Object.entries(e.bones || {});
  if (list.length) for (let f = 1; f <= c.N; f++) {
    const base = e.free ? 0 : low(M, world(M, c.r[f], c.l[f])), mv = [];
    for (const [b, B] of list) {
      const v = offset(c, B, f);
      if (v[0] || v[1] || v[2]) o.r[f][b] = angles(mul(rot(c.r[f][b]), rot(v.slice(0, 3).map((x) => x * D2))), f > 1 ? o.r[f - 1][b] : c.r[f][b]);
      if (v[3] || v[4] || v[5]) mv.push([b, v.slice(3)]);
    }
    if (!e.free) o.l[f][1][1] += Math.round(base - low(M, world(M, o.r[f], o.l[f])));
    for (const [b, v] of mv) o.l[f][b] = o.l[f][b].map((x, i) => Math.round(x + v[i]));
  }
  if (e.len && e.len !== c.N) o = resample(M, o, e.len);
  if ((e.adv ?? 1) !== 1) for (let f = 1; f <= o.N; f++) o.l[f][0] = o.l[f][0].map((x) => Math.round(x * e.adv));
  for (const p of o.loops) if (p.c === 255 || !p.c) for (let b = 1; b < M.n; b++) {
    o.r[p.e][b] = o.r[p.s][b].slice();
    o.l[p.e][b] = o.l[p.s][b].slice();
  }
  return o;
}
const place = (N, n, f) => N < 2 ? 1 : 1 + (f - 1) * (n - 1) / (N - 1);
const mq = (m) => {
  const t = m[0] + m[4] + m[8];
  let q;
  if (t > 0) {
    const s = Math.sqrt(t + 1) * 2;
    q = [(m[7] - m[5]) / s, (m[2] - m[6]) / s, (m[3] - m[1]) / s, s / 4];
  } else if (m[0] > m[4] && m[0] > m[8]) {
    const s = Math.sqrt(1 + m[0] - m[4] - m[8]) * 2;
    q = [s / 4, (m[1] + m[3]) / s, (m[2] + m[6]) / s, (m[7] - m[5]) / s];
  } else if (m[4] > m[8]) {
    const s = Math.sqrt(1 + m[4] - m[0] - m[8]) * 2;
    q = [(m[1] + m[3]) / s, s / 4, (m[5] + m[7]) / s, (m[2] - m[6]) / s];
  } else {
    const s = Math.sqrt(1 + m[8] - m[0] - m[4]) * 2;
    q = [(m[2] + m[6]) / s, (m[5] + m[7]) / s, s / 4, (m[3] - m[1]) / s];
  }
  return q;
};
const qm = ([x, y, z, w]) => [1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w), 2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w), 2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)];
const quat = (r) => mq(rot(r));
function resample(M, c, N) {
  const o = { ...c, N, r: [], l: [] }, to = (f) => Math.max(1, Math.min(N, Math.round(place(c.N, N, f))));
  for (let f = 1; f <= N; f++) {
    const x = place(N, c.N, f), a = Math.min(c.N, Math.floor(x + 1e-6)), z = Math.min(c.N, a + 1), k = Math.max(0, x - a);
    o.l[f] = c.l[a].map((p, b) => p.map((q, i) => Math.round(q + (c.l[z][b][i] - q) * k)));
    o.r[f] = c.r[a].map((p, b) => {
      if (k < 1e-6) return p.slice();
      const A = quat(p);
      let B = quat(c.r[z][b]);
      if (A.reduce((s, q, i) => s + q * B[i], 0) < 0) B = B.map((q) => -q);
      const Q = A.map((q, i) => q + (B[i] - q) * k), h = Math.hypot(...Q);
      return angles(qm(Q.map((q) => q / h)), f > 1 ? o.r[f - 1][b] : p);
    });
  }
  const uniq = (L, k) => {
    const s = /* @__PURE__ */ new Set();
    return L.filter((x) => !s.has(k(x)) && s.add(k(x)));
  };
  o.loops = c.loops.map((p) => ({ ...p, s: to(p.s), e: to(p.e) })).filter((p) => p.e > p.s);
  o.sounds = uniq(c.sounds.map((s) => ({ ...s, f: to(s.f) })), (s) => s.f + "/" + s.s);
  o.tex = c.tex.map((t) => ({ ...t, f: to(t.f) }));
  return o;
}
const hash = (b) => {
  let h = 2166136261;
  for (const x of b) h = Math.imul(h ^ x, 16777619);
  return (h >>> 0).toString(16).padStart(8, "0") + b.length.toString(16);
};
export {
  ap,
  resample,
  qm,
  angles,
  apply,
  empty,
  hash,
  load,
  low,
  mul,
  offset,
  place,
  quat,
  read,
  rot,
  save,
  tr,
  transfer,
  world,
  write
};
