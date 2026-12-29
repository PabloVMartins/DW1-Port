// Models made of closed pieces, one for each bone, show their joints in the game, which draws the triangles from far to near without a
// depth test: the lids between two pieces come through with the light of a surface that looks up or down, the light of the two edges
// is not the same, and a gap opens when the joint bends.
import { pose } from "./pose.js";
const sub = (a, b) => a.map((x, i) => x - b[i]), dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
const unit = (a) => { const h = Math.hypot(...a) || 1; return a.map((x) => x / h); };
const turn = (R, v) => [0, 3, 6].map((r) => R[r] * v[0] + R[r + 1] * v[1] + R[r + 2] * v[2]);
const back = (R, v) => [0, 1, 2].map((r) => R[r] * v[0] + R[r + 3] * v[1] + R[r + 6] * v[2]);
const mean = (L) => [0, 1, 2].map((i) => L.reduce((s, p) => s + p[i], 0) / L.length);
const RAY = unit([0.31, 0.87, 0.39]);

// is the point inside the closed surface F?
function inside(q, F) {
  let n = 0;
  for (const [a, b, c] of F) {
    const e = sub(b, a), f = sub(c, a), h = cross(RAY, f), d = dot(e, h);
    if (Math.abs(d) < 1e-9) continue;
    const s = sub(q, a), u = dot(s, h) / d, k = cross(s, e), v = dot(RAY, k) / d;
    if (u >= 0 && v >= 0 && u + v <= 1 && dot(f, k) / d > 0) n++;
  }
  return n % 2 === 1;
}

// links: pairs of bones that touch. bulge: how far a flat lid goes into the other piece, compared to its radius.
// split: bones whose triangles become four, so that they are sorted better against the pieces around them.
// The model has to be in a pose in which the pieces fit: the first frame of its animation 0.
export function joints(m, links, { bulge = 0.5, split = [] } = {}) {
  const W = pose(m, m.clips[0].trs, 0), at = (b, p) => turn(W[b].M, p).map((x, i) => x + W[b].t[i]), home = (b, p) => back(W[b].M, sub(p, W[b].t)).map((x) => x / dot(W[b].M.slice(0, 3), W[b].M.slice(0, 3)));
  const near = {}, faces = {}, used = new Set(links.flat());
  for (const [a, b] of links) { (near[a] ??= []).push(b); (near[b] ??= []).push(a); }
  const T = m.tris.map((t) => { if (!used.has(t.b)) return { t }; const P = t.p.map((p) => at(t.b, p)), F = cross(sub(P[1], P[0]), sub(P[2], P[0])); (faces[t.b] ??= []).push(P); return { t, P, F, u: unit(F) }; });
  for (const x of T) {
    if (!x.P) continue;
    const q = mean(x.P).map((y, i) => y + x.u[i]);
    x.lid = near[x.t.b].some((b) => faces[b] && inside(q, faces[b]));
  }
  // one light for all the corners that meet in a point, from the faces that can be seen
  const spots = [], spot = (p) => { let s = spots.find((o) => Math.hypot(...sub(o.p, p)) < 1.6); if (!s) spots.push(s = { p, n: [0, 0, 0], on: false }); return s; };
  for (const x of T) if (x.P) x.S = x.P.map(spot);
  for (const x of T) if (x.P && !x.lid) for (const s of x.S) { s.n = s.n.map((y, i) => y + x.F[i]); s.on = true; }
  const light = (x, own) => { const L = x.S.map((s) => s.on ? unit(s.n) : null), some = L.filter(Boolean); return L.map((n, i) => n || (some.length ? unit(mean(some)) : own[i])); };
  const out = [];
  T.forEach((x) => {
    if (!x.P) { out.push(x.t); return; }
    if (x.lid) return;
    out.push({ ...x.t, n: light(x, x.t.n.map((n) => unit(turn(W[x.t.b].R, n)))).map((n) => back(W[x.t.b].R, n)) });
  });
  // the lids: a flat one becomes a dome that goes into the other piece, so that a bent joint stays closed
  const lids = T.filter((x) => x.P && x.lid), same = (a, b) => Math.hypot(...sub(a, b)) < 1e-3;
  while (lids.length) {
    const L = [lids.pop()], b = L[0].t.b;
    for (let i = 0; i < L.length; i++) for (let j = lids.length - 1; j >= 0; j--) if (lids[j].t.b === b && lids[j].P.some((p) => L[i].P.some((q) => same(p, q))) && dot(lids[j].u, L[0].u) > -0.5) L.push(...lids.splice(j, 1));
    const axis = unit([0, 1, 2].map((i) => L.reduce((s, x) => s + x.F[i], 0)));
    if (!L.every((x) => dot(x.u, axis) > 0.96)) {
      for (const x of L) out.push({ ...x.t, n: light(x, x.t.n.map((n) => unit(turn(W[b].R, n)))).map((n) => back(W[b].R, n)) });
      continue;
    }
    const edges = L.flatMap((x) => [0, 1, 2].map((i) => ({ x, i, j: (i + 1) % 3 }))), rim = edges.filter((e) => !edges.some((o) => o !== e && same(o.x.P[o.i], e.x.P[e.j]) && same(o.x.P[o.j], e.x.P[e.i])));
    const c = mean(rim.map((e) => e.x.P[e.i])), r = rim.reduce((s, e) => s + Math.hypot(...sub(e.x.P[e.i], c)), 0) / rim.length, h = r * bulge, tip = c.map((x, i) => x + axis[i] * h);
    // the light of the side: away from the middle of the lid
    const out1 = (p) => { const d = sub(p, c), k = dot(d, axis); return unit(d.map((x, i) => x - k * axis[i])); };
    const uv = (e, k) => k < 2 ? e.x.t.uv[k ? e.j : e.i] : [0, 1].map((q) => Math.round(e.x.t.uv.reduce((s, z) => s + z[q], 0) / 3));
    const ring = 0.7, up = (p) => c.map((x, i) => x + (p[i] - x) * ring + axis[i] * h * 0.7);
    for (const e of rim) {
      const p = e.x.P[e.i], q = e.x.P[e.j], S = e.x.S, np = S[e.i].on ? unit(S[e.i].n) : out1(p), nq = S[e.j].on ? unit(S[e.j].n) : out1(q), nt = unit(mean([np, nq]));
      const add = (P, N, U) => out.push({ ...e.x.t, p: P.map((y) => home(b, y)), n: N.map((y) => back(W[b].R, y)), uv: U });
      const A = uv(e, 0), B = uv(e, 1), C = uv(e, 2);
      add([p, q, up(p)], [np, nq, np], [A, B, C]);
      add([up(p), q, up(q)], [np, nq, nq], [C, B, C]);
      add([up(p), up(q), tip], [np, nq, nt], [C, C, C]);
    }
  }
  const half = (a, b, r = (x) => x) => a.map((x, i) => r((x + b[i]) / 2)), parts = (V, r) => { const [a, b, c] = V, d = half(a, b, r), e = half(b, c, r), f = half(c, a, r); return [[a, d, f], [d, b, e], [f, e, c], [d, e, f]]; };
  const quarter = (t) => { const P = parts(t.p), N = t.n && parts(t.n), U = t.uv && parts(t.uv, Math.floor); return P.map((p, i) => ({ ...t, p, n: N && N[i].map(unit), uv: U && U[i] })); };
  return { ...m, tris: out.flatMap((t) => split.includes(t.b) ? quarter(t) : [t]) };
}
