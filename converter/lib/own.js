// Writes a model with its own skeleton and animations in the format of Digimon World (MMD, TIM, skeleton).
// Bone 0 is the Digimon in the map, bone b of the model becomes b + 1. One key per frame, 20 frames per second.
import { atlas } from "./atlas.js";
import { pose } from "./pose.js";
const U = 2048 / Math.PI;
function angles(m, prev = [0, 0, 0]) {
  const near = (a, p) => {
    const v = Math.round(a * U);
    return p + ((v - p + 2048) % 4096 + 4096) % 4096 - 2048;
  }, s = Math.max(-1, Math.min(1, m[2])), y = Math.asin(s);
  let A;
  if (Math.abs(s) > 0.9999) {
    const z = prev[2] / U;
    A = [[Math.atan2(m[7], m[4]) - Math.sign(s) * z, y, z]];
  } else {
    const x = Math.atan2(-m[5], m[8]), z = Math.atan2(-m[1], m[0]);
    A = [[x, y, z], [x + Math.PI, Math.PI - y, z + Math.PI]];
  }
  const C = A.map((a) => a.map((v, i) => near(v, prev[i]))), cost = (c) => c.reduce((t, v, i) => t + Math.abs(v - prev[i]), 0);
  return C.reduce((a, b) => cost(b) < cost(a) ? b : a);
}
const rot = (x, y, z, w) => [1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w), 2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w), 2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)];
function convert(m, takes, { scale = 1, moves = 0, spare = null } = {}) {
  const n = m.bones.length, tex = atlas(m, m.tris, spare), objs = Array.from({ length: n }, () => ({ V: /* @__PURE__ */ new Map(), N: /* @__PURE__ */ new Map(), P: [] })), key = (M, a) => {
    const s = a.join();
    if (!M.has(s)) M.set(s, M.size);
    return M.get(s);
  };
  m.tris.forEach((t, i) => {
    const O = objs[t.b], u = tex.uv[i];
    let N = t.n;
    if (!N) {
      const [a, b, c2] = t.p, e = b.map((x, k) => x - a[k]), f = c2.map((x, k) => x - a[k]), q = [e[1] * f[2] - e[2] * f[1], e[2] * f[0] - e[0] * f[2], e[0] * f[1] - e[1] * f[0]], l = Math.hypot(...q) || 1;
      N = [0, 0, 0].map(() => q.map((x) => -x / l));
    }
    const c = [2, 1, 0].map((q) => ({ v: key(O.V, t.p[q].map((x) => Math.round(x * scale))), n: key(O.N, N[q].map((x) => Math.max(-4096, Math.min(4096, Math.round(x * 512) * 8)))), uv: u.uv[q] }));
    if (new Set(c.map((z) => z.v)).size === 3) O.P.push({ cl: 488 + u.pal << 6, abr: m.mats[t.m].abr, c });
  });
  const use = objs.map((o, i) => i).filter((i) => objs[i].P.length), sk = new Uint8Array((n + 1) * 2).fill(255);
  sk[1] = 255;
  for (let b = 0; b < n; b++) {
    sk[b * 2 + 2] = use.includes(b) ? use.indexOf(b) : 255;
    sk[b * 2 + 3] = m.bones[b].parent + 1;
  }
  const w = [], w16 = (x) => w.push(x & 255, x >> 8 & 255), w32 = (x) => {
    w16(x);
    w16(x >>> 16);
  }, set = (o, x) => {
    for (let i = 0; i < 4; i++) w[o + i] = x >>> i * 8 & 255;
  };
  w32(8);
  w32(0);
  w32(65);
  w32(0);
  w32(use.length);
  const tab = w.length;
  for (let i = 0; i < use.length * 7; i++) w32(0);
  use.forEach((b, i) => {
    const O = objs[b], h = tab + i * 28;
    set(h + 16, w.length - tab);
    set(h + 20, O.P.length);
    for (const p of O.P) {
      const semi = p.abr >= 0;
      w.push(9, 6, 0, 52 | (semi ? 2 : 0));
      p.c.forEach((c, j) => {
        w.push(...c.uv);
        w16(j === 0 ? p.cl : j === 1 ? 5 | (semi ? p.abr << 5 : 0) : 0);
      });
      p.c.forEach((c) => {
        w16(c.n);
        w16(c.v);
      });
    }
    set(h, w.length - tab);
    set(h + 4, O.V.size);
    for (const s of O.V.keys()) {
      s.split(",").forEach((x) => w16(+x));
      w16(0);
    }
    set(h + 8, w.length - tab);
    set(h + 12, O.N.size);
    for (const s of O.N.keys()) {
      s.split(",").forEach((x) => w16(+x));
      w16(0);
    }
  });
  set(4, w.length);
  const at = w.length, cnt = Math.max(46 + moves, ...Object.keys(takes).map((k) => +k + 1));
  for (let i = 0; i < cnt; i++) w32(0);
  for (const k of Object.keys(takes).map(Number).sort((a, b) => a - b)) {
    const T = takes[k], F = T.frames, N = F.length;
    set(at + k * 4, w.length - at);
    w16(N);
    const val = [];
    F.forEach((fr, f) => val.push(fr.map((e, b) => [...angles(rot(...e[1]), f ? val[f - 1][b].slice(0, 3) : [0, 0, 0]), ...e[0].map((x) => Math.round(x * scale))])));
    for (let b = 0; b < n; b++) val[0][b].forEach(w16);
    const mov = Array(n).fill(true);
    for (let f = 1; f <= N; f++) {
      if (T.loop && T.loop[1] === f) {
        w16(8192 | f);
        w16(T.loop[0]);
        mov.fill(true);
      }
      if (T.loop && T.loop[0] === f) {
        w16(4351);
        mov.fill(true);
      }
      for (const [t, s] of T.sounds || []) if (t === f) {
        w16(16384 | f);
        w16(s);
      }
      w16(f);
      if (T.move) {
        w16(32768 | 4032);
        w16(1);
        [0, 0, 0, 0, 0, f < N ? Array.isArray(T.move) ? T.move[f - 1] || 0 : T.move : 0].forEach(w16);
      }
      for (let b = 0; b < n; b++) {
        const d = f < N ? val[f][b].map((x, i) => x - val[f - 1][b][i]) : [0, 0, 0, 0, 0, 0], any = d.some((x) => x);
        if (!any && !mov[b]) continue;
        mov[b] = any;
        w16(32768 | 4032 | b + 1);
        w16(1);
        d.forEach(w16);
      }
    }
    w16(0);
    while (w.length & 3) w16(0);
  }
  while (w.length & 3) w.push(0);
  return { mmd: Uint8Array.from(w), tim: tex.tim, sk, tex: tex.scale, eye: tex.eye };
}
function sample(m, c, f) {
  const n = m.bones.length, a = Math.max(0, Math.min(c.n - 1, Math.floor(f))), b = Math.min(c.n - 1, a + 1), k = f - a;
  return m.bones.map((_, i) => {
    const p = (a * n + i) * 10, q = (b * n + i) * 10, T = c.trs, t = [0, 1, 2].map((j) => T[p + j] + (T[q + j] - T[p + j]) * k);
    let A = [3, 4, 5, 6].map((j) => T[p + j]), B = [3, 4, 5, 6].map((j) => T[q + j]);
    if (A.reduce((s, x, j) => s + x * B[j], 0) < 0) B = B.map((x) => -x);
    const Q = A.map((x, j) => x + (B[j] - x) * k), l = Math.hypot(...Q);
    return [t, Q.map((x) => x / l)];
  });
}
export {
  angles,
  convert,
  sample
};
