import { qmul, setTRS } from "./psx.js";
// Puts the bones of a model in an order where every parent comes before its children, as Digimon World needs
// (some models of Digital Card Battle list the hips after the chest).
export function reorder(m, order) {
  const n = m.bones.length, to = [];
  order.forEach((o, i) => { to[o] = i; });
  const clips = m.clips.map((c) => {
    const trs = new Float32Array(c.trs.length);
    for (let f = 0; f < c.n; f++) order.forEach((o, i) => trs.set(c.trs.subarray((f * n + o) * 10, (f * n + o) * 10 + 10), (f * n + i) * 10));
    return { ...c, trs };
  });
  return {
    ...m, clips, mats: m.mats, vram: m.vram,
    bones: order.map((o) => ({ ...m.bones[o], parent: m.bones[o].parent < 0 ? -1 : to[m.bones[o].parent] })),
    rest: order.map((o) => m.rest[o]),
    tris: m.tris.map((t) => ({ ...t, b: to[t.b] }))
  };
}

// The same, when the skeleton itself changes: `parents` has the new parent of each bone (-1 = none). Every bone stays where it is in
// the world in every frame. For models whose hips hang from the chest, or are a skeleton apart.
export function reroot(m, order, parents) {
  const n = order.length, to = [], conj = (q) => [-q[0], -q[1], -q[2], q[3]], turn = (q, v) => qmul(qmul(q, [...v, 0]), conj(q)).slice(0, 3);
  order.forEach((o, i) => { to[o] = i; });
  const clips = m.clips.map((c) => {
    const trs = new Float32Array(c.trs.length);
    for (let f = 0; f < c.n; f++) {
      const W = [], world = (o) => {
        if (W[o]) return W[o];
        const x = [...c.trs.subarray((f * n + o) * 10, (f * n + o) * 10 + 10)], t = x.slice(0, 3), q = x.slice(3, 7), p = m.bones[o].parent;
        if (p < 0) return W[o] = { t, q, s: x.slice(7) };
        const P = world(p);
        return W[o] = { t: turn(P.q, t).map((y, k) => y + P.t[k]), q: qmul(P.q, q), s: x.slice(7) };
      };
      order.forEach((o, i) => {
        const w = world(o), P = parents[i] < 0 ? null : world(order[parents[i]]), k = P && conj(P.q);
        setTRS({ trs }, n, f, i, P ? turn(k, w.t.map((y, j) => y - P.t[j])) : w.t, P ? qmul(k, w.q) : w.q, w.s);
      });
    }
    return { ...c, trs };
  });
  return { ...m, clips, mats: m.mats, vram: m.vram, bones: parents.map((parent) => ({ parent })), tris: m.tris.map((t) => ({ ...t, b: to[t.b] })) };
}
