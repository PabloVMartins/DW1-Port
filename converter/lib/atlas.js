// Fits the textures of a model in the space that Digimon World has for one species (256x128, 16 palettes of 16 colors).
const W = 256, H = 128;
function texel(vr, m, u, v) {
  const p = vr.p, px = (m.tpage & 15) * 64, py = (m.tpage >> 4 & 1) * 256, d = m.tpage >> 7 & 3, cx = (m.clut & 63) * 16, cy = m.clut >> 6 & 511, row = (py + v & 511) * 1024;
  if (d === 0) return p[cy * 1024 + (cx + (p[row + (px + (u >> 2) & 1023)] >> (u & 3) * 4 & 15) & 1023)];
  if (d === 1) return p[cy * 1024 + (cx + (p[row + (px + (u >> 1) & 1023)] >> (u & 1) * 8 & 255) & 1023)];
  return p[row + (px + u & 1023)];
}
const rgb = (c) => [c & 31, c >> 5 & 31, c >> 10 & 31], dist = (a, b) => {
  if (!a !== !b) return 4e3;
  if (a === b) return 0;
  const x = rgb(a), y = rgb(b);
  return (x[0] - y[0]) ** 2 * 3 + (x[1] - y[1]) ** 2 * 6 + (x[2] - y[2]) ** 2 * 2 + ((a ^ b) & 32768 ? 60 : 0);
};
function reduce(map, n = 16) {
  let L = [...map].map(([c, w]) => ({ c, w })), err = 0;
  if (L.length > 72) {
    const g = /* @__PURE__ */ new Map();
    for (const { c, w } of L) {
      const k = c ? c & 32768 | c & 29596 || 1 : 0, o = g.get(k);
      if (!o || w > o.w) g.set(k, { c, w: (o?.w || 0) + w });
      else o.w += w;
    }
    L = [...g.values()].sort((a, b) => b.w - a.w).slice(0, 160);
  }
  while (L.length > n) {
    let b = 1e18, bi = 0, bj = 1;
    for (let i = 0; i < L.length; i++) for (let j = i + 1; j < L.length; j++) {
      const d = dist(L[i].c, L[j].c) * L[i].w * L[j].w / (L[i].w + L[j].w);
      if (d < b) {
        b = d;
        bi = i;
        bj = j;
      }
    }
    const x = L[bi], y = L[bj], w = x.w + y.w;
    err += b;
    if (x.c && y.c) {
      const p = rgb(x.c), q = rgb(y.c), m = p.map((v, i) => Math.round((v * x.w + q[i] * y.w) / w));
      x.c = m[0] | m[1] << 5 | m[2] << 10 | (x.w > y.w ? x.c : y.c) & 32768 || 1;
    } else x.c = x.w > y.w ? x.c : y.c;
    x.w = w;
    L.splice(bj, 1);
  }
  return { pal: L.map((x) => x.c), err };
}
function pack(rs, s) {
  const o = rs.map((r, i) => ({ i, a: r.align || 1, w: r.fixed?.[0] ?? Math.ceil(Math.max(1, Math.ceil(r.w * s)) / (r.align || 1)) * (r.align || 1), h: r.fixed?.[1] ?? Math.max(1, Math.ceil(r.h * s)) })).sort((a, b) => b.h - a.h || b.w - a.w), sky = new Int16Array(W), out = [];
  for (const r of o) {
    if (r.w > W || r.h > H) return null;
    let by = 1e9, bx = -1;
    for (let x = 0; x + r.w <= W; x += r.a) {
      let y = 0;
      for (let k = 0; k < r.w && y < by; k++) if (sky[x + k] > y) y = sky[x + k];
      if (x + r.w > 224 && y + r.h > 96) y = 1e9;
      if (y < by) {
        by = y;
        bx = x;
      }
    }
    if (by + r.h > H || bx < 0) return null;
    for (let k = 0; k < r.w; k++) sky[bx + k] = by + r.h;
    out[r.i] = { x: bx, y: by, w: r.w, h: r.h };
  }
  return out;
}
// spare: { tri, copies, size: [width, height] }: empty room for versions of a part of the piece of texture of that triangle
// (an eye that opens and closes), in columns that the game can copy (multiples of 4 pixels). The places come in `eye`:
// [x, y, width, height], the piece first.
// A list of { piece: [x, y, width, height], from: [[x, y]...], size }: the versions are on the disc already, each at its place of the
// same texture. All the triangles inside `piece` share it, a piece and its versions have one palette, and `eye` has the piece and its versions for each one of the list.
function atlas(m, tris, spare) {
  const tint = (t) => {
    if (!t.c) return null;
    const a = [0, 1, 2].map((k) => Math.min(255, Math.round(t.c.reduce((s2, c) => s2 + c[k], 0) / t.c.length / 16) * 16));
    return a.every((x) => Math.abs(x - 128) < 9) ? null : a;
  }, dye = (c, a) => !a || !c ? c : [0, 1, 2].reduce((s2, k) => s2 | Math.min(31, Math.round((c >> k * 5 & 31) * a[k] / 128)) << k * 5, c & 32768) || 1;
  const by = /* @__PURE__ */ new Map();
  tris.forEach((t, i) => {
    const mt = m.mats[t.m];
    if (!t.uv) return;
    const tn = tint(t), k = mt.tpage + "/" + mt.clut + "/" + tn, u = t.uv.map((x) => x[0]), v = t.uv.map((x) => x[1]), r = { x0: Math.min(...u), y0: Math.min(...v), x1: Math.max(...u), y1: Math.max(...v), t: [i], mt, tn };
    (by.get(k) || by.set(k, []).get(k)).push(r);
  });
  const rects = [];
  for (const L of by.values()) {
    for (let again = true; again; ) {
      again = false;
      for (let i = 0; i < L.length; i++) for (let j = L.length - 1; j > i; j--) {
        const a = L[i], b = L[j], x0 = Math.min(a.x0, b.x0), y0 = Math.min(a.y0, b.y0), x1 = Math.max(a.x1, b.x1), y1 = Math.max(a.y1, b.y1), ar = (r) => (r.x1 - r.x0 + 1) * (r.y1 - r.y0 + 1);
        if ((x1 - x0 + 1) * (y1 - y0 + 1) <= (ar(a) + ar(b)) * 1.04) {
          Object.assign(a, { x0, y0, x1, y1 });
          a.t.push(...b.t);
          L.splice(j, 1);
          again = true;
        }
      }
    }
    rects.push(...L);
  }
  const flat = /* @__PURE__ */ new Map();
  tris.forEach((t, i) => {
    if (t.uv) return;
    const a = [0, 1, 2].map((k) => (t.c ? t.c.reduce((s2, c2) => s2 + c2[k], 0) / t.c.length : 128) >> 3), c = a[0] | a[1] << 5 | a[2] << 10 | (m.mats[t.m].abr >= 0 ? 32768 : 0) || 1057;
    (flat.get(c) || flat.set(c, []).get(c)).push(i);
  });
  const eyes = [];
  if (Array.isArray(spare)) for (const { piece: [x, y, w, h], from, size } of spare) {
    const L = rects.filter((r) => r.x0 >= x && r.y0 >= y && r.x1 < x + w && r.y1 < y + h && r.mt.clut === (rects.find((q) => q.x0 >= x && q.y0 >= y && q.x1 < x + w && q.y1 < y + h).mt.clut));
    const o = { ...L[0], x0: x, y0: y, x1: x + w - 1, y1: y + h - 1, t: L.flatMap((r) => r.t), align: 4, kin: `versions ${eyes.length}` };
    for (const r of L) rects.splice(rects.indexOf(r), 1);
    const all = [o, ...from.map(([a, b]) => ({ ...o, x0: a, y0: b, x1: a + size[0] - 1, y1: b + size[1] - 1, t: [] }))];
    rects.push(...all);
    eyes.push(...all);
  }
  else if (spare) {
    const o = rects.find((r) => r.t.includes(spare.tri));
    o.align = 4;
    eyes.push(o);
    for (let i = 0; i < spare.copies; i++) { const c = { ...o, t: [], fixed: spare.size }; rects.push(c); eyes.push(c); }
  }
  for (const [c, t] of flat) rects.push({ x0: 0, y0: 0, x1: 1, y1: 1, t, color: c });
  for (const r of rects) {
    r.w = r.x1 - r.x0 + 1;
    r.h = r.y1 - r.y0 + 1;
    r.px = new Uint16Array(r.w * r.h);
    r.hist = /* @__PURE__ */ new Map();
    for (let y = 0; y < r.h; y++) for (let x = 0; x < r.w; x++) {
      const c = r.color ?? dye(texel(m.vram, r.mt, r.x0 + x & 255, r.y0 + y & 255), r.tn);
      r.px[y * r.w + x] = c;
      r.hist.set(c, (r.hist.get(c) || 0) + 1);
    }
  }
  let P = [];
  for (const r of rects) {
    const key = r.kin ?? [...r.hist.keys()].sort((a, b) => a - b).join();
    const o = P.find((p) => p.key === key);
    if (o) {
      o.r.push(r);
      r.hist.forEach((w, c) => o.hist.set(c, (o.hist.get(c) || 0) + w));
    } else P.push({ key, r: [r], hist: new Map(r.hist) });
  }
  for (const p of P) Object.assign(p, reduce(p.hist));
  const joinH = (a, b) => {
    const h = new Map(a.hist);
    b.hist.forEach((w, c) => h.set(c, (h.get(c) || 0) + w));
    return h;
  }, memo = /* @__PURE__ */ new Map();
  P.forEach((p, i) => p.id = i);
  let nid = P.length;
  const extra = (a, b) => {
    const k = a.id + "," + b.id;
    let v = memo.get(k);
    if (v == null) {
      const u = /* @__PURE__ */ new Set([...a.hist.keys(), ...b.hist.keys()]);
      let e = 0;
      if (u.size > 16) {
        const [s2, l] = a.hist.size < b.hist.size ? [a, b] : [b, a];
        s2.hist.forEach((w, c) => {
          let d = 1e9;
          for (const q of l.pal) {
            const z = dist(c, q);
            if (z < d) d = z;
          }
          e += d * w;
        });
        e *= 0.5;
      } else e = -20 + u.size;
      memo.set(k, v = e);
    }
    return v;
  };
  while (P.length > 15) {
    let b = 1e18, bi, bj;
    for (let i = 0; i < P.length; i++) for (let j = i + 1; j < P.length; j++) {
      const e = extra(P[i], P[j]);
      if (e < b) {
        b = e;
        bi = i;
        bj = j;
      }
    }
    const x = P[bi], y = P[bj], hist = joinH(x, y);
    P.splice(bj, 1);
    P[bi] = { id: nid++, r: [...x.r, ...y.r], hist, ...reduce(hist) };
  }
  let s = 1, pos;
  for (; !(pos = pack(rects, s)); s *= 0.97) if (s < 0.05) throw new Error("textura grande demais");
  const idx = new Uint8Array(W * H), uv = [], pals = P.map((p) => {
    while (p.pal.length < 16) p.pal.push(0);
    return p.pal;
  });
  P.forEach((p, pi) => {
    for (const r of p.r) {
      const q = pos[rects.indexOf(r)], near = /* @__PURE__ */ new Map();
      for (let y = 0; y < q.h; y++) for (let x = 0; x < q.w; x++) {
        const c = r.px[Math.min(r.h - 1, Math.floor((y + 0.5) * r.h / q.h)) * r.w + Math.min(r.w - 1, Math.floor((x + 0.5) * r.w / q.w))];
        let i = near.get(c);
        if (i == null) {
          let d = 1e18;
          p.pal.forEach((z, k) => {
            const e = dist(c, z);
            if (e < d) {
              d = e;
              i = k;
            }
          });
          near.set(c, i);
        }
        idx[(q.y + y) * W + q.x + x] = i;
      }
      for (const t of r.t) uv[t] = { pal: pi, uv: tris[t].uv ? tris[t].uv.map(([u, v]) => [q.x + Math.min(q.w - 1, Math.round((u - r.x0) * (q.w - 1) / Math.max(1, r.w - 1))), q.y + Math.min(q.h - 1, Math.round((v - r.y0) * (q.h - 1) / Math.max(1, r.h - 1)))]) : [[q.x, q.y], [q.x + q.w - 1, q.y], [q.x, q.y + q.h - 1]] };
    }
  });
  const T = new Uint8Array(18432), tv = new DataView(T.buffer);
  [[0, 16], [4, 8], [8, 524], [12, 488 << 16], [16, 16 | 16 << 16], [532, 16396], [536, 320], [540, 64 | 128 << 16]].forEach(([a, x]) => tv.setUint32(a, x >>> 0, true));
  pals.forEach((p, r) => p.forEach((c, i) => tv.setUint16(20 + (r * 16 + i) * 2, c, true)));
  for (let i = 0; i < idx.length; i += 2) T[544 + i / 2] = idx[i] | idx[i + 1] << 4;
  const eye = eyes.map((r) => { const q = pos[rects.indexOf(r)]; return [q.x, q.y, q.w, q.h]; });
  return { tim: T, uv, scale: s, pals: pals.length, eye };
}
export {
  atlas,
  texel
};
