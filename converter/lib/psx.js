// PS1 formats shared by the games: TIM textures, TMD models, and the model and animation in memory.
import { dv } from "./disc.js";
class Vram {
  constructor() {
    this.p = new Uint16Array(1024 * 512);
  }
  put(x, y, w, h, src) {
    for (let r = 0; r < h; r++) for (let c = 0; c < w; c++) this.p[(y + r & 511) * 1024 + (x + c & 1023)] = src[r * w + c];
  }
  copy(sx, sy, w, h, dx, dy) {
    const t = new Uint16Array(w * h);
    for (let r = 0; r < h; r++) for (let c = 0; c < w; c++) t[r * w + c] = this.p[(sy + r & 511) * 1024 + (sx + c & 1023)];
    this.put(dx, dy, w, h, t);
  }
  clone() {
    const v = new Vram();
    v.p.set(this.p);
    return v;
  }
}
function words(b, at, n) {
  const o = new Uint16Array(n);
  for (let i = 0; i < n; i++) o[i] = b[at + i * 2] | b[at + i * 2 + 1] << 8;
  return o;
}
function readTim(b, at = 0) {
  const v = dv(b);
  if (at + 20 > b.length || v.getUint32(at, true) !== 16) return null;
  const flags = v.getUint32(at + 4, true), t = { mode: flags & 7, end: 0 };
  let o = at + 8;
  const block = () => {
    if (o + 12 > b.length) return null;
    const len = v.getUint32(o, true), [x, y, w, h] = [4, 6, 8, 10].map((k) => v.getUint16(o + k, true));
    if (o + 12 + w * h * 2 > b.length || len < 12) return null;
    const r = { x, y, w, h, px: words(b, o + 12, w * h) };
    o += len;
    return r;
  };
  if (flags & 8) {
    t.clut = block();
    if (!t.clut) return null;
  }
  t.img = block();
  if (!t.img) return null;
  t.end = o;
  return t;
}
function loadTims(vram, b, at = 0) {
  const list = [];
  for (let t; t = readTim(b, at); at = t.end) {
    for (const r of [t.clut, t.img]) if (r) vram.put(r.x, r.y, r.w, r.h, r.px);
    list.push(t);
  }
  return list;
}
function decodePage(vram, m) {
  const out = new Uint8Array(256 * 256 * 4), p = vram.p, px = (m.tpage & 15) * 64, py = (m.tpage >> 4 & 1) * 256, depth = m.tpage >> 7 & 3, cx = (m.clut & 63) * 16, cy = m.clut >> 6 & 511;
  for (let y = 0, o = 0; y < 256; y++) for (let x = 0; x < 256; x++, o += 4) {
    const row = (py + y & 511) * 1024;
    let c;
    if (depth === 0) c = p[cy * 1024 + (cx + (p[row + (px + (x >> 2) & 1023)] >> (x & 3) * 4 & 15) & 1023)];
    else if (depth === 1) c = p[cy * 1024 + (cx + (p[row + (px + (x >> 1) & 1023)] >> (x & 1) * 8 & 255) & 1023)];
    else c = p[row + (px + x & 1023)];
    const r = c & 31, g = c >> 5 & 31, bl = c >> 10 & 31;
    out[o] = r << 3 | r >> 2;
    out[o + 1] = g << 3 | g >> 2;
    out[o + 2] = bl << 3 | bl >> 2;
    out[o + 3] = c === 0 ? 0 : m.abr >= 0 && c & 32768 ? 128 : 255;
  }
  return out;
}
const s16 = (x) => x << 16 >> 16;
const TAU = Math.PI * 2;
const qx = (a) => [Math.sin(a / 2), 0, 0, Math.cos(a / 2)], qy = (a) => [0, Math.sin(a / 2), 0, Math.cos(a / 2)], qz = (a) => [0, 0, Math.sin(a / 2), Math.cos(a / 2)];
const qmul = (a, b) => [a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1], a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0], a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3], a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]];
const psxQuat = (x, y, z, order) => {
  const k = TAU / 4096, q = { X: qx(x * k), Y: qy(y * k), Z: qz(z * k) };
  return qmul(qmul(q[order[0]], q[order[1]]), q[order[2]]);
};
const qnorm = (q) => {
  const n = Math.hypot(...q) || 1;
  return q.map((v) => v / n);
};
function decompose(m) {
  const s = [0, 1, 2].map((c) => Math.hypot(m[c], m[3 + c], m[6 + c]));
  if (Math.min(...s) < 1e-6) return { q: [0, 0, 0, 1], s };
  const r = m.map((v, i) => v / s[i % 3]);
  const det = r[0] * (r[4] * r[8] - r[5] * r[7]) - r[1] * (r[3] * r[8] - r[5] * r[6]) + r[2] * (r[3] * r[7] - r[4] * r[6]);
  if (det < 0) {
    s[0] = -s[0];
    r[0] = -r[0];
    r[3] = -r[3];
    r[6] = -r[6];
  }
  const t = r[0] + r[4] + r[8];
  let q;
  if (t > 0) {
    const k = Math.sqrt(t + 1) * 2;
    q = [(r[7] - r[5]) / k, (r[2] - r[6]) / k, (r[3] - r[1]) / k, k / 4];
  } else {
    const i = r[4] > r[0] ? r[8] > r[4] ? 2 : 1 : r[8] > r[0] ? 2 : 0, j = (i + 1) % 3, k = (i + 2) % 3, a = (x, y) => r[x * 3 + y], w = Math.sqrt(Math.max(1e-9, 1 + a(i, i) - a(j, j) - a(k, k))) * 2;
    q = [0, 0, 0, (a(k, j) - a(j, k)) / w];
    q[i] = w / 4;
    q[j] = (a(j, i) + a(i, j)) / w;
    q[k] = (a(k, i) + a(i, k)) / w;
  }
  return { q: qnorm(q), s };
}
function newClip(o, n, bones) {
  return Object.assign({ id: 0, name: "", fps: 30, loop: -1, events: [], hide: null }, o, { n, trs: new Float32Array(n * bones * 10) });
}
function setTRS(c, bones, f, b, t, q, s) {
  const o = (f * bones + b) * 10, a = c.trs;
  if (f) {
    const p = o - bones * 10;
    if (a[p + 3] * q[0] + a[p + 4] * q[1] + a[p + 5] * q[2] + a[p + 6] * q[3] < 0) q = q.map((v) => -v);
  }
  a.set(t, o);
  a.set(q, o + 3);
  a.set(s, o + 7);
}
function setHide(c, bones, f, b, on) {
  if (!on && !c.hide) return;
  c.hide ||= new Uint8Array(c.n * bones);
  c.hide[f * bones + b] = on ? 1 : 0;
}
class Model {
  constructor(name) {
    this.name = name;
    this.bones = [];
    this.tris = [];
    this.mats = [];
    this.key = /* @__PURE__ */ new Map();
    this.clips = [];
    this.vram = new Vram();
    this.eyes = [];
    this.warn = [];
  }
  mat(tpage, clut, abr) {
    const tex = tpage != null, k = tex ? `${tpage & 415}/${clut & 32767}/${abr}` : `cor/${abr}`;
    let i = this.key.get(k);
    if (i == null) {
      i = this.mats.length;
      this.key.set(k, i);
      this.mats.push(tex ? { tpage: tpage & 415, clut: clut & 32767, abr } : { tpage: null, abr });
    }
    return i;
  }
}
function readTmd(b, at = 0) {
  const v = dv(b);
  if (v.getUint32(at, true) !== 65) throw new Error("invalid TMD");
  const count = v.getUint32(at + 8, true), base = at + 12, out = [];
  if (count > 512) throw new Error("TMD com objetos demais");
  for (let i = 0; i < count; i++) {
    const h = base + i * 28, [vt, nv, nt, nn, pt, np] = [0, 4, 8, 12, 16, 20].map((k) => v.getUint32(h + k, true));
    const vec = (o2, k) => [v.getInt16(o2 + k * 8, true), v.getInt16(o2 + k * 8 + 2, true), v.getInt16(o2 + k * 8 + 4, true)];
    const tris = [];
    let o = base + pt;
    for (let p = 0; p < np; p++) {
      const ilen = b[o + 1], flag = b[o + 2], mode = b[o + 3], next = o + 4 + ilen * 4;
      if (mode >> 5 !== 1) {
        o = next;
        continue;
      }
      const quad = mode & 8, tex = mode & 4, gour = mode & 16, nolight = flag & 1 || mode & 1, nvx = quad ? 4 : 3;
      let q = o + 4, clut = 0, tpage = null;
      const uv = [];
      if (tex) {
        clut = v.getUint16(q + 2, true);
        tpage = v.getUint16(q + 6, true);
        for (let k = 0; k < nvx; k++) uv.push([b[q + k * 4], b[q + k * 4 + 1]]);
        q += nvx * 4;
      }
      const nc = flag & 4 ? nvx : nolight ? gour ? nvx : 1 : tex ? 0 : 1, col = [];
      for (let k = 0; k < nc; k++, q += 4) col.push([b[q], b[q + 1], b[q + 2]]);
      const idx = [], nor = [], nnr = nolight ? 0 : gour ? nvx : 1;
      for (let k = 0; k < nvx; k++) {
        if (k < nnr) {
          nor.push(v.getUint16(q, true));
          q += 2;
        }
        idx.push(v.getUint16(q, true));
        q += 2;
      }
      o = next;
      if (idx.some((k) => k >= nv)) throw new Error("TMD: vertex outside the object");
      for (const f of quad ? [[2, 1, 0], [1, 2, 3]] : [[2, 1, 0]]) tris.push({
        p: f.map((k) => vec(base + vt, idx[k])),
        n: nor.length && nor.every((k) => k < nn) ? f.map((k) => vec(base + nt, nor[nor.length > 1 ? k : 0]).map((c) => c / 4096)) : null,
        uv: tex ? f.map((k) => uv[k]) : null,
        c: col.length ? f.map((k) => col[col.length > 1 ? k : 0]) : null,
        tpage,
        clut,
        abr: mode & 2 ? tex ? tpage >> 5 & 3 : 0 : -1
      });
    }
    out.push(tris);
  }
  return out;
}
function addTmd(model, bone, tris) {
  for (const t of tris) model.tris.push({ b: bone, m: model.mat(t.tpage, t.clut, t.abr), p: t.p, n: t.n, uv: t.uv, c: t.c });
}
export {
  Model,
  Vram,
  addTmd,
  decodePage,
  decompose,
  loadTims,
  newClip,
  psxQuat,
  qmul,
  qnorm,
  qx,
  qy,
  qz,
  readTim,
  readTmd,
  s16,
  setHide,
  setTRS,
  words
};
