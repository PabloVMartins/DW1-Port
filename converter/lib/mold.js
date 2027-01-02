// For small species whose body comes from a model of the disc: rounder, with other parts, and written again.
export const sub = (a, b) => a.map((x, i) => x - b[i]), dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
export const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
export const unit = (a) => { const h = Math.hypot(...a) || 1; return a.map((x) => x / h); };

// the points and the triangles of the first piece of a model of the disc
export function shape(mmd) {
  const v = new DataView(mmd.buffer, mmd.byteOffset, mmd.byteLength), t = v.getUint32(0, true) + 12, [va, vn, , , pa, pn] = [0, 4, 8, 12, 16, 20].map((o) => v.getUint32(t + o, true));
  const V = Array.from({ length: vn }, (_, i) => [0, 2, 4].map((j) => v.getInt16(t + va + i * 8 + j, true))), T = [];
  for (let i = 0, o = t + pa; i < pn; i++, o += 28) T.push([18, 22, 26].map((j) => v.getUint16(o + j, true)));
  return { V, T };
}
export function normals({ V, T }) {
  const N = V.map(() => [0, 0, 0]);
  for (const t of T) {
    const [a, b, c] = t.map((i) => V[i]), n = cross(sub(c, a), sub(b, a));      // the front is clockwise
    for (const i of t) n.forEach((x, j) => { N[i][j] += x; });
  }
  return N.map(unit);
}
// each triangle becomes four, and the new points follow the curve of the surface
export function smooth(S, floor) {
  const N = normals(S), V = S.V.map((p) => p.slice()), T = [], made = {};
  const half = (a, b) => made[Math.min(a, b) + "/" + Math.max(a, b)] ??= V.push(V[a].map((x, i) => {
    const d = sub(V[b], V[a]);
    return (x + V[b][i]) / 2 - (dot(d, N[a]) * N[a][i] - dot(d, N[b]) * N[b][i]) / 8;
  })) - 1;
  for (const [a, b, c] of S.T) {
    const d = half(a, b), e = half(b, c), f = half(c, a);
    T.push([a, d, f], [d, b, e], [f, e, c], [d, e, f]);
  }
  for (const p of V) p[1] = Math.min(p[1], floor);
  return { V, T };
}
// steps: the animations that move forward, which keep the way ahead of the original, so that a smaller body is not left behind
export function resize(clips, size, steps = []) {
  for (const [k, c] of Object.entries(clips)) c.l = c.l.map((f) => f && f.map((p, b) => p.map((x, i) => b === 0 && i === 2 && steps.includes(+k) ? x : Math.round(x * size))));
  return clips;
}
// The pieces in the format of the game (TMD): triangles with texture and light, all with the first palette. A piece is a list of
// surfaces { V: points, T: triangles, N: normals, uv: (point, normal, index) => place in the texture, pal: another palette }. size: 1 = as it was drawn; the clips go through resize() with the same one
export function tmd(pieces, size = 1) {
  const made = pieces.map((parts) => {
    const V = [], N = [], P = [];
    for (const { V: v, T, N: n, uv, pal = 0 } of parts) {
      const o = V.length;
      v.forEach((p, i) => { V.push(p.map((x) => Math.round(x * size))); N.push(n[i].map((x) => Math.round(x * 4096))); });
      for (const t of T) {
        const [a, b, c] = t.map((i) => V[o + i]);
        if (cross(sub(b, a), sub(c, a)).some((x) => x)) P.push(t.map((i) => ({ i: o + i, uv: uv(v[i], n[i], i), pal })));
      }
    }
    return { V, N, P };
  });
  let at = pieces.length * 28;
  const b = new Uint8Array(12 + at + made.reduce((s, { V, N, P }) => s + P.length * 28 + (V.length + N.length) * 8, 0)), d = new DataView(b.buffer);
  [0x41, 0, pieces.length].forEach((x, i) => d.setUint32(i * 4, x, true));
  made.forEach(({ V, N, P }, m) => {
    const v = at + P.length * 28;
    [v, V.length, v + V.length * 8, N.length, at, P.length, 0].forEach((x, i) => d.setUint32(12 + m * 28 + i * 4, x, true));
    P.forEach((p, k) => {
      const o = 12 + at + k * 28;
      b.set([9, 6, 0, 0x34], o);
      p.forEach(({ i, uv }, j) => { b.set(uv, o + 4 + j * 4); d.setUint16(o + 16 + j * 4, i, true); d.setUint16(o + 18 + j * 4, i, true); });
      d.setUint16(o + 6, 488 + p[0].pal << 6, true); d.setUint16(o + 10, 5, true);
    });
    [...V, ...N].forEach((p, k) => p.forEach((x, j) => d.setInt16(12 + v + k * 8 + j * 2, x, true)));
    at = v + (V.length + N.length) * 8;
  });
  return b;
}
// A closed skin over rings that go from one end to the other, each one with the same number of points; the first and the last ring
// may be a single place. Clockwise from outside when the rings go down and the points turn from the front (-z) to the right (+x)
export function skin(rings) {
  const n = rings[0].length, V = rings.flat().map((p) => p.slice()), T = [];
  for (let i = 0; i < rings.length - 1; i++) for (let j = 0; j < n; j++) {
    const k = (j + 1) % n, a = i * n + j, b = i * n + k, c = a + n, d = b + n;
    T.push([a, b, c], [b, d, c]);
  }
  return { V, T };
}
// A round tube through the places of L: [x, y, z, radius]. flat: how thick it is towards `ref`, which must not be the way it goes
export function tube(L, flat = 1, sides = 12, ref = [0, 0, 1]) {
  return skin(L.map((p, i) => {
    const a = L[Math.max(0, i - 1)], b = L[Math.min(L.length - 1, i + 1)], dir = unit([0, 1, 2].map((j) => b[j] - a[j])), u = unit(cross(dir, ref)), v = cross(u, dir);
    return Array.from({ length: sides }, (_, j) => { const q = Math.PI * 2 * j / sides, c = Math.cos(q) * p[3], s = Math.sin(q) * p[3] * flat; return [0, 1, 2].map((k) => p[k] + u[k] * c + v[k] * s); });
  }));
}
// the same piece on the other side (-x)
export const mirror = (S) => ({ V: S.V.map(([x, y, z]) => [-x, y, z]), T: S.T.map(([a, b, c]) => [a, c, b]) });
