// For small species without a skeleton of the disc: animations with the size of the bones (squash and stretch), which lib/anim.js
// leaves out, and parts that swing by themselves (horns, ears, tails).
import * as A from "./anim.js";
import { unzlibSync } from "./inflate.js";

const U = 2048 / Math.PI, s16 = (x) => x << 16 >> 16, round = (x) => Math.round(x + 1e-6);
export const unpack = (h) => unzlibSync(Uint8Array.from(h.match(/../g), (x) => parseInt(x, 16)));
export const bytes = (h) => Uint8Array.from(h.match(/../g), (x) => parseInt(x, 16));

// the 2D picture goes in the free corner of the texture, with the last palette
export function picture(tim, px, palette) {
  for (let y = 0; y < 32; y++) tim.set(px.subarray(y * 16, y * 16 + 16), 544 + (96 + y) * 128 + 112);
  tim.set(palette, 500);
  return tim;
}
// the voice of the little ones outside battles: the first set of the disc
export async function voice(disc) { return (await disc.read(disc.find(/VLALL\.VHB$/).lba, 30720)).slice(); }

// a model with a single animation, the pose in which it was drawn, in the format of the game
export function start(model, sk, rest) {
  const n = sk.length / 2, zero = rest.map(() => [0, 0, 0]);
  const c = { N: 1, r: [, zero], l: [, rest], s: [, rest.map(() => [4096, 4096, 4096])], loops: [], sounds: [], tex: [] };
  return A.load(file(model, { 0: c }, n), sk);
}
export function file(model, clips, n) {
  const ks = Object.keys(clips).map(Number).sort((a, b) => a - b), cnt = ks.at(-1) + 1, tab = new Uint32Array(cnt), parts = [];
  let o = cnt * 4;
  for (const k of ks) { const b = write(clips[k], n); tab[k] = o; parts.push(b); o += b.length; }
  const r = new Uint8Array(8 + model.length + o);
  r.set(new Uint8Array(Uint32Array.of(8, 8 + model.length).buffer)); r.set(model, 8);
  let p = 8 + model.length;
  for (const b of [new Uint8Array(tab.buffer), ...parts]) { r.set(b, p); p += b.length; }
  return r;
}
// the animations of a model of the disc, with the size of each bone in each frame: c.s
export function sizes(M) {
  const v = new DataView(M.b.buffer, M.b.byteOffset, M.b.byteLength);
  for (const k in M.clips) {
    const c = M.clips[k];
    let o = M.base + v.getUint32(M.base + k * 4, true);
    const g = () => { const x = v.getInt16(o, true); o += 2; return x; };
    g();
    const S = Array.from({ length: M.n }, () => [4096, 4096, 4096]), mo = Array.from({ length: M.n * 3 }, () => ({ d: 0, sub: 0, re: 0, c: 0, s: 1 }));
    for (let b = 1; b < M.n; b++) { if (c.sc) S[b] = [g(), g(), g()]; o += 12; }
    c.s = [];
    for (let f = 1; f <= c.N; f++) {
      if (f > 1) mo.forEach((m, i) => {
        let x = m.d;
        if (m.sub && (m.c -= m.sub) <= 0) { m.c += m.re; x += m.s; }
        S[Math.floor(i / 3)][i % 3] = s16(S[Math.floor(i / 3)][i % 3] + x);
      });
      c.s[f] = S.map((x) => x.slice());
      for (;;) {
        const w = v.getUint16(o, true), op = w >> 12;
        if (op === 1) { o += 2; continue; }
        if ((w & 4095) !== f) break;
        o += 2;
        if (op === 0) while (v.getInt16(o, true) < 0) {
          const h = g(), d = g();
          for (let q = 0; q < 9; q++) if (h & 16384 >> q) {
            const x = g();
            if (q > 2) continue;
            const m = mo[(h & 63) * 3 + q];
            m.d = Math.trunc(x / d); m.sub = Math.abs(x % d); m.s = x < 0 ? -1 : 1; m.re = m.c = d;
          }
        } else o += op === 3 ? 6 : 2;
      }
    }
  }
  return M;
}
export function write(c, n) {
  const w = [], W = (x) => w.push(x & 65535), full = c.s.some((f) => f && f.some((b) => b.some((x) => x !== 4096))), from = full ? 0 : 3;
  const at = (f, b) => [...c.s[f][b], ...c.r[f][b], ...c.l[f][b]];
  W(c.N | (full ? 32768 : 0));
  for (let b = 1; b < n; b++) at(1, b).slice(from).forEach(W);
  let was = null;
  for (let f = 1; f <= c.N; f++) {
    for (const p of c.loops) if (p.e === f) { W(8192 | f); W(p.s); was = null; }
    for (const p of c.loops) if (p.s === f) { W(4096 | p.c); was = null; }
    W(f);
    const now = [];
    for (let b = 0; b < n; b++) {
      const x = at(f, b), y = f < c.N ? at(f + 1, b) : x, d = x.map((v, i) => i > 2 && i < 6 ? ((y[i] - v + 2048) % 4096 + 4096) % 4096 - 2048 : s16(y[i] - v));
      now.push(d);
      const k = d.map((_, i) => i).filter((i) => i >= from && (!was || was[b][i] !== d[i]));
      if (!k.length) continue;
      W(k.reduce((h, i) => h | 16384 >> i, 32768 | b)); W(1);
      k.forEach((i) => W(d[i]));
    }
    was = now;
    for (const t of c.tex) if (t.f === f) { W(12288 | f); for (let i = 0; i < 6; i += 2) W(t.b[i] | t.b[i + 1] << 8); }
    for (const s of c.sounds) if (s.f === f) { W(16384 | f); W(s.s); }
  }
  W(0);
  if (w.length & 1) W(0);
  return new Uint8Array(Uint16Array.from(w).buffer);
}
export function world(M, r, l, s) {
  const W = [{ M: [1, 0, 0, 0, 1, 0, 0, 0, 1], t: [0, 0, 0] }], ap = (m, v) => [0, 3, 6].map((i) => m[i] * v[0] + m[i + 1] * v[1] + m[i + 2] * v[2]);
  for (let b = 1; b < M.n; b++) {
    const p = W[M.par[b]];
    W[b] = { M: A.mul(p.M, A.rot(r[b]).map((x, i) => x * (s ? s[b][i % 3] / 4096 : 1))), t: ap(p.M, l[b]).map((x, i) => x + p.t[i]) };
  }
  return W;
}
// Height of the body in each frame so that it touches the ground when the other one does; in the air, it goes on between the
// touches around it. It never enters the ground, and changes little from one frame to the next.
export function level(want, now, loops, step = 5) {
  const n = want.length, air = want.map((x) => x < -12), G = want.map((_, f) => f).filter((f) => !air[f]);
  if (!G.length) G.push(want.indexOf(Math.max(...want)));
  const k = want.map((x, f) => {
    const a = G.filter((g) => g <= f).at(-1) ?? G[0], b = G.find((g) => g >= f) ?? G.at(-1), K = (g) => want[g] - now[g];
    return round(Math.min(air[f] ? -now[f] : K(f), K(a) + (K(b) - K(a)) * (b > a ? (f - a) / (b - a) : 0)));
  });
  for (let again = true; again;) {
    again = false;
    const low = (f, x) => { if (x < k[f]) { k[f] = x; again = true; } };
    for (let f = 1; f < n; f++) low(f, k[f - 1] + step);
    for (let f = n - 2; f >= 0; f--) low(f, k[f + 1] + step);
    for (const p of loops) if (p.e <= n) { low(p.s - 1, k[p.e - 1]); low(p.e - 1, k[p.s - 1]); }
  }
  return k;
}
// The bones of `chain` hang from each other and are moved only by the body: each one is a spring that is late when the body speeds up
// or turns. `sway`: how much they move by themselves, in radians; `side`: they also open to that side.
export function swing(M, c, chain, { gain = 0.012, stiff = 0.16, damp = 0.3, most = 0.5, sway = 0.03, side = 0, beat = 30 } = {}) {
  const whole = c.loops.find((p) => p.s === 1 && p.e === c.N), T = whole ? c.N - 1 : c.N, turns = whole ? 4 : 1, root = M.par[chain[0]], pos = [], up = [];
  for (let f = 1; f <= c.N; f++) {
    const w = world(M, c.r[f], c.l[f], c.s && c.s[f]), Q = w[root].M, tip = c.l[f][chain[0]];
    pos.push([0, 3, 6].map((i, j) => w[root].t[j] + Q[i] * tip[0] + Q[i + 1] * tip[1] + Q[i + 2] * tip[2])); up.push(Q);
  }
  const speed = (i) => { const f = whole ? (i % T + T) % T : Math.max(0, Math.min(c.N - 1, i)), a = pos[f], b = pos[whole ? f + 1 : Math.min(c.N - 1, f + 1)]; return a.map((x, j) => b[j] - x); };
  const st = chain.map(() => [0, 0, 0, 0]), out = [];
  for (let i = 0; i < T * turns; i++) {
    const a = speed(i), z = speed(i - 1), d = a.map((x, j) => Math.max(-40, Math.min(40, x - z[j]))), Q = up[whole ? i % T : i];
    const own = [0, 1, 2].map((j) => Q[j] * d[0] + Q[j + 3] * d[1] + Q[j + 6] * d[2]);       // in the axes of the body
    const push = [(own[1] + own[2]) * gain, -(own[0] + own[1] * side) * gain];
    out.push(chain.map((_, k) => {
      const s = st[k];
      for (let q = 0; q < 2; q++) {
        s[q + 2] += push[q] * (1 + 0.3 * k) - s[q] * stiff / (1 + 0.5 * k) - s[q + 2] * damp;
        s[q] = Math.max(-most, Math.min(most, s[q] + s[q + 2]));
      }
      const t = 2 * Math.PI * (i % T) / (whole ? T / Math.max(1, Math.round(T / beat)) : beat) - k * 0.8, fade = whole ? 1 : Math.min(1, i / 6, (T - 1 - i) / 6);
      return [s[0] + sway * Math.sin(t) * fade, s[1] + side * sway * Math.sin(t) * fade];
    }));
  }
  for (let f = 1; f <= c.N; f++) {
    const v = out[whole ? T * (turns - 1) + (f - 1) % T : f - 1];
    chain.forEach((b, k) => { c.r[f][b] = [round(v[k][0] * U), 0, round(v[k][1] * U)]; });
  }
  for (const p of c.loops) if (p.e <= c.N) for (const b of chain) c.r[p.e][b] = c.r[p.s][b].slice();
  return c;
}
// Keeps a loose part (the bone `b` and the ones that hang from it) above the ground: up(f, k) raises it k steps in the frame f. It
// is raised little by little in the frames around the ones that need it.
export function lift(M, c, b, up, most = 16) {
  const mine = [b], need = [0];
  for (let i = b + 1; i < M.n; i++) if (mine.includes(M.par[i])) mine.push(i);
  const V = M.V.map((v, i) => mine.includes(i) ? v : []), deep = (f) => A.low({ n: M.n, V }, world(M, c.r[f], c.l[f], c.s && c.s[f]));
  for (let f = 1; f <= c.N; f++) {
    const keep = mine.map((i) => c.r[f][i].slice());
    let k = 0;
    while (k < most && deep(f) > 4) { up(f, 1); k++; }
    mine.forEach((i, j) => { c.r[f][i] = keep[j]; });
    need[f] = k;
  }
  for (let f = 1; f <= c.N; f++) up(f, Math.max(...[-3, -2, -1, 0, 1, 2, 3].map((d) => (need[f + d] || 0) * (1 - Math.abs(d) / 4))));
  for (let f = 1; f <= c.N; f++) for (const i of mine) c.r[f][i] = c.r[f][i].map(round);
}
// Swaps of the pieces of the texture. eyes: [frame, version]; mouths: the same
export function faces(c, eyes, mouths, EYES, MOUTHS) {
  const one = (L, P) => L.filter((x, i) => !i || x[1] !== L[i - 1][1]).map(([f, k]) => ({ f, b: [...bytes(P[k])] }));
  c.tex = [...one(eyes, EYES), ...one(mouths, MOUTHS)].sort((a, b) => a.f - b.f);
  return c;
}
// The values of the key frames L, [frame, ...n values], in the frame f
export const ease = (x) => { const t = Math.max(0, Math.min(1, x)); return t * t * (3 - 2 * t); };
export function pose(L, f, n = 5) {
  const i = L.findIndex((k) => k[0] >= f), at = (k) => Array.from({ length: n }, (_, j) => k[j + 1] || 0);
  if (i <= 0) return at(i ? L.at(-1) : L[0]);
  const [a, b] = [at(L[i - 1]), at(L[i])], t = ease((f - L[i - 1][0]) / (L[i][0] - L[i - 1][0]));
  return a.map((x, j) => x + (b[j] - x) * t);
}
// Size of a body of one piece (bones 1 and 2, its base `floor` below the middle) from key frames [frame, wide, high]: always on the ground
export function melt(c, floor, keys) {
  for (let f = 1; f <= c.N; f++) {
    const i = Math.max(1, keys.findIndex((k) => k[0] >= f)), [a, b] = [keys[i - 1], keys[i]], t = ease((f - a[0]) / (b[0] - a[0])), [w, h] = [1, 2].map((j) => (a[j] + (b[j] - a[j]) * t) * 4096);
    c.r[f][1] = [0, 0, 0]; c.r[f][2] = [0, 0, 0]; c.l[f][1] = [0, Math.round(-floor * h / 4096), 0]; c.l[f][2] = [0, 0, 0];
    c.s[f][1] = [4096, 4096, 4096]; c.s[f][2] = [w, h, w].map(Math.round);
  }
}
