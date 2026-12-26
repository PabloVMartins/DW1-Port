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
