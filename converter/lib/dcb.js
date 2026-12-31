// Digimon Digital Card Battle: models and animations. Format from ReGame-Labs/dcb_decomp and SDCaFlo/dcb_model_viewer (MIT).
import { dv, ascii } from "./disc.js";
import { Model, loadTims, newClip, setTRS, setHide, psxQuat, s16 } from "./psx.js";
const id = "dcb", title = "Digital Card Battle";
const NAMES = ["Idle", "Attack 1", "Attack 2", "Finisher", "Hurt", "Defeat", "Victory", "Guard"];
const detect = (d) => !!d.find(/(^|\/)F\.DRV$/) && !!d.find(/(^|\/)B\.DRV$/);
async function drv(disc, f) {
  const out = /* @__PURE__ */ new Map(), rd = (o, n) => disc.read(f.lba + o / 2048, n), dir = async (sec, pre, dep) => {
    const n = Math.min(32768, f.size - sec * 2048);
    if (n < 32 || dep > 6) return;
    const b = await rd(sec * 2048, n), v = dv(b);
    for (let o = 0; o + 32 <= b.length; o += 32) {
      const key = v.getUint32(o, true);
      if (!key) break;
      const s = v.getUint32(o + 4, true), z = v.getUint32(o + 8, true), nm = ascii(b, o + 16, 16).trim();
      if (key === 128) {
        if (s !== sec) await dir(s, pre + nm + "/", dep + 1);
      } else if (s * 2048 + z <= f.size) {
        const ext = ascii(b, o + 1, 3);
        out.set((pre + nm + (ext ? "." + ext : "")).toUpperCase(), { get: () => rd(s * 2048, z), z });
      }
    }
  };
  await dir(0, "", 0);
  return out;
}
function unpack(b) {
  let pos = 0, buf = 0, left = 0;
  const bit = () => {
    if (!left) {
      buf = pos < b.length ? b[pos++] : 0;
      left = 8;
    }
    return buf >> --left & 1;
  }, bits = (n) => {
    let x = 0;
    while (n--) x = x << 1 | bit();
    return x;
  };
  const size = bits(16) * 65536 + bits(16);
  if (!size || size > 8e6) throw new Error("invalid compressed animation");
  const L = new Int32Array(544), R = new Int32Array(544), win = new Uint8Array(4096), out = new Uint8Array(size);
  let nx = 0, w = 4078, o = 0, k = 4096, root = 0;
  const tree = () => {
    if (bit()) {
      const n = nx++;
      if (n >= 543) throw new Error("invalid tree");
      L[n] = tree();
      R[n] = tree();
      return n;
    }
    return bits(9);
  };
  while (o < size) {
    if (k === 4096) {
      nx = 272;
      root = tree();
      k = 0;
    }
    let s = root;
    while (s >= 272) s = bit() ? R[s] : L[s];
    k++;
    if (s < 256) {
      out[o++] = s;
      win[w] = s;
      w = w + 1 & 4095;
    } else {
      const p = bits(12);
      for (let i = 0; i < s - 253 && o < size; i++) {
        const c = win[p + i & 4095];
        out[o++] = c;
        win[w] = c;
        w = w + 1 & 4095;
      }
    }
  }
  return out;
}
async function list(disc) {
  const F = await drv(disc, disc.find(/(^|\/)F\.DRV$/)), B = await drv(disc, disc.find(/(^|\/)B\.DRV$/)), nm = /* @__PURE__ */ new Map(), cdd = [...B].find(([k]) => k.endsWith("CARD2.CDD"));
  if (cdd) {
    const b = await cdd[1].get(), n = dv(b).getUint16(4, true);
    for (let i = 0, o = 8; i < n && o + 316 <= b.length; i++, o += 316) {
      const s = ascii(b, o + 3, 22).trim(), k = b[o + 229];
      if (/^[\x20-\x7e]{3,}$/.test(s)) nm.has(k) ? nm.get(k).includes(s) || nm.get(k).push(s) : nm.set(k, [s]);
    }
  }
  return [...F].filter(([k]) => /(^|\/)\d{3}\.PAK$/.test(k)).map(([k, e]) => {
    const num = +k.match(/(\d{3})\.PAK$/)[1], [name, ...alias] = nm.get(num) || [`Modelo ${num}`];
    return { num, name, alias, file: k, load: async () => parse(name, await e.get()) };
  }).sort((a, b) => a.num - b.num);
}
function chunks(b) {
  const v = dv(b), out = [];
  for (let o = 0; o + 8 <= b.length; ) {
    const t = v.getInt16(o, true), s = v.getInt16(o + 2, true), z = v.getInt32(o + 4, true);
    if (t < 0 || z < 0) break;
    out.push({ t, s, b: b.subarray(o + 8, o + 8 + z) });
    o += 8 + z;
  }
  return out;
}
function parse(name, pak) {
  const m = new Model(name), cs = Array.isArray(pak) ? pak : chunks(pak), mb = cs.find((c) => c.t === 0)?.b;
  if (!mb) throw new Error("PAK sem modelo");
  const tl = cs.filter((c) => c.t === 5).flatMap((c) => loadTims(m.vram, c.b)), v = dv(mb), n = v.getUint16(16, true), rest = [];
  if (!n || n > 32) throw new Error("invalid number of bones");
  for (let i = 0; i < n; i++) {
    const p = mb[20 + i];
    m.bones.push({ parent: p < n && p !== i ? p : -1 });
    rest.push([4, 6, 8].map((k) => v.getInt16(52 + i * 12 + k, true)));
  }
  m.rest = rest;
  let pos = 52 + n * 12;
  for (let i = 0; i < n; i++) {
    while (pos + 12 <= mb.length && v.getUint32(pos, true) !== 809782607) pos++;
    if (pos + 12 > mb.length) throw new Error(`parte ${i} sem OMD0`);
    const at = pos, no = v.getUint32(at + 8, true);
    let end = at + 12 + 24 * no;
    for (let k = 0; k < no; k++) {
      const h = at + 12 + 24 * k;
      if (v.getUint32(h, true)) {
        m.warn.push(`parte ${i}: objeto com reflexo ignorado`);
        continue;
      }
      end = mesh(m, i, mb, v, at + v.getUint32(h + 20, true), tl);
    }
    pos = end;
  }
  for (const c of cs.filter((c2) => c2.t === 1).sort((a, b) => a.s - b.s)) try {
    clip(m, n, rest, c.s, unpack(c.b));
  } catch (e) {
    m.warn.push(`Animation ${c.s}: ${e.message}`);
  }
  return m;
}
function mesh(m, bone, b, v, o, tl) {
  const u = (p) => v.getUint32(p, true), covers = (tp, cl) => tl.find((t) => t.clut && (tp & 15) * 64 > t.img.x - 256 && (tp & 15) * 64 <= t.img.x + t.img.w && cl >> 6 >= t.clut.y && cl >> 6 < t.clut.y + t.clut.h);
  let g = u(o);
  o += 4;
  while (g--) {
    const nv = u(o), V = [];
    o += 4;
    for (let i = 0; i < nv; i++, o += 8) V.push([0, 2, 4].map((k) => v.getInt16(o + k, true)));
    let nc = u(o);
    o += 4;
    const C = [];
    while (nc--) {
      const rgb = [b[o + 1], b[o + 2], b[o + 3]], k = b[o];
      o += 4;
      if (!k) C.push([rgb, null]);
      for (let i = 0; i < k; i++, o += 8) C.push([rgb, [0, 2, 4].map((q) => v.getInt16(o + q, true) / 4096)]);
    }
    for (let h; h = u(o); ) {
      o += 4;
      const quad = h & 8, tex = h & 4, gour = h & 16, semi = h & 2, n0 = quad ? 4 : 3;
      const vtx = (p) => {
        const c = v.getUint16(p, true), q = v.getUint16(p + 2, true) >> 3;
        if (q >= nv) throw new Error("vertex outside the mesh");
        return { p: V[q], c: C[(c - nv * 8) / 4] || C[0] || [[128, 128, 128], null], uv: null };
      };
      for (const [fan, cnt] of [[1, h >>> 20], [0, h >> 8 & 4095]]) for (let e = 0; e < cnt; e++) {
        let runs = v.getUint16(o, true);
        const len = v.getUint16(o + 2, true);
        o += 4;
        while (runs--) {
          const q = [];
          for (let i = 0; i < n0; i++) q.push(vtx(o + i * 4));
          o += n0 * 4;
          let tp = 0, cl = 0;
          if (tex) {
            cl = v.getUint16(o + 2, true);
            tp = v.getUint16(o + 6, true);
            for (let i = 0; i < n0; i++) q[i].uv = [b[o + i * 4], b[o + i * 4 + 1]];
            o += n0 * 4;
          }
          if (tex && !covers(tp, cl) && tl[0]?.clut) {
            cl = tl[0].clut.y << 6 | tl[0].clut.x >> 4;
          }
          const mt = tex ? m.mat(tp, cl, semi ? tp >> 5 & 3 : -1) : m.mat(null, 0, semi ? 0 : -1);
          const emit = (flip) => {
            for (const f of quad ? [[2, 1, 0], [1, 2, 3]] : [[2, 1, 0]]) {
              const t = (flip ? [f[2], f[1], f[0]] : f).map((i) => q[i]), cc = gour ? t.map((x) => x.c) : t.map(() => q[0].c);
              m.tris.push({ b: bone, m: mt, p: t.map((x) => x.p), n: cc.every((x) => x[1]) ? cc.map((x) => x[1]) : null, uv: tex ? t.map((x) => x.uv) : null, c: cc.some((x) => x[0].some((y) => y !== 128)) || !tex ? cc.map((x) => x[0]) : null });
            }
          };
          emit(0);
          for (let k = 1; k < len; k++) {
            const a = [];
            const s = quad ? 2 : 1;
            for (let i = 0; i < s; i++) a.push(vtx(o + i * 4));
            o += s * 4;
            if (tex) {
              for (let i = 0; i < s; i++) a[i].uv = [b[o + i * 4], b[o + i * 4 + 1]];
              o += s * 4;
            }
            if (quad) {
              if (k & 1) {
                q[2] = a[0];
                q[3] = a[1];
              } else if (fan) {
                q[1] = a[0];
                q[3] = a[1];
              } else {
                q[0] = a[0];
                q[1] = a[1];
              }
            } else if (fan) q[k & 1 ? 2 : 1] = a[0];
            else q[[1, 2, 0][k % 3]] = a[0];
            emit(k & 1);
          }
        }
      }
    }
    o += 4;
  }
  return o;
}
const T = Math.trunc;
function clip(m, n, rest, idx, b) {
  const v = dv(b), nk = v.getUint32(0, true);
  if (!nk || b.length < 4 + nk * 772) throw new Error("invalid size");
  const K = [], ev = [];
  for (let k = 0; k < nk; k++) {
    const o = 4 + k * 772, r = [];
    for (let i = 0; i < n; i++) {
      const g = [];
      for (let q = 0; q < 12; q++) g.push(v.getInt16(o + 4 + i * 24 + q * 2, true));
      r.push({ v: [...g.slice(0, 3), ...g.slice(4, 7), ...g.slice(8, 11)], hide: g[3] !== 0 });
    }
    K.push({ d: v.getInt16(o, true), snd: v.getInt16(o + 2, true), r });
  }
  const lk = v.getInt16(4 + 4 + 22, true), loopKey = lk >= 0 && lk < nk ? lk : -1, sh = (c) => c < 3 ? 20 : 16, val = new Int32Array(n * 9), vel = new Int32Array(n * 9), a0 = new Int32Array(n * 9), a1 = new Int32Array(n * 9);
  for (let i = 0; i < n; i++) for (let c = 0; c < 9; c++) val[i * 9 + c] = K[0].r[i].v[c] << sh(c);
  let rows = [], hides = [], hide = K[0].r.map((x) => x.hide), marks = [];
  const snap = () => {
    rows.push(val.slice());
    hides.push(hide);
  };
  const go = (k, next) => {
    const h = Math.max(1, K[k].d), len = h * 2, nl = next >= 0 ? Math.max(1, K[next].d * 2) : 1;
    hide = K[k].r.map((x) => x.hide);
    if (K[k].snd) ev.push({ t: rows.length / 2, type: "som", som: K[k].snd - 1 });
    for (let i = 0; i < n; i++) for (let c = 0; c < 9; c++) {
      const j = i * 9 + c, s = sh(c), to = K[k].r[i].v[c], nx = next >= 0 ? K[next].r[i].v[c] : to, st = (c < 3 ? T(val[j] / 1048576) : val[j] >> 16) << s, sl = T(((to << s) - st | 0) / len);
      val[j] = st;
      const ed = T((T((nx - to << s | 0) / nl) + sl | 0) / 2), mid = (sl * 2 | 0) - T((ed + vel[j] | 0) / 2) | 0;
      a0[j] = T((mid - vel[j] | 0) / h);
      a1[j] = T((ed - mid | 0) / h);
    }
    for (let f = 1; f <= len; f++) {
      snap();
      for (let j = 0; j < val.length; j++) {
        val[j] += vel[j];
        vel[j] += f <= h ? a0[j] : a1[j];
      }
    }
  };
  const cycle = () => {
    for (let k = 1; k < nk; k++) {
      marks[k] = rows.length;
      go(k, k + 1 < nk ? k + 1 : loopKey);
    }
    if (loopKey >= 0) go(loopKey, loopKey + 1 < nk ? loopKey + 1 : loopKey);
  };
  cycle();
  let loop = -1;
  if (loopKey === 0 && nk > 1) {
    rows = [];
    hides = [];
    ev.length = 0;
    cycle();
    loop = 0;
  } else if (loopKey >= 0) loop = loopKey + 1 < nk ? marks[loopKey + 1] >> 1 : 0;
  snap();
  const pick = rows.map((_, i) => i).filter((i) => !(i & 1) || i === rows.length - 1), cl = newClip({ id: idx, name: NAMES[idx] || `Animation ${idx}`, fps: 30, loop, events: ev }, pick.length, n);
  pick.forEach((r, f) => {
    const x = rows[r];
    for (let i = 0; i < n; i++) {
      const o = i * 9, q = (c) => T(x[o + c] / 1048576), t = (c) => x[o + c] >> 16;
      setTRS(cl, n, f, i, [0, 1, 2].map((c) => t(3 + c) + rest[i][c]), psxQuat(q(0), q(1), q(2), "YXZ"), [6, 7, 8].map((c) => t(c) / 4096));
      setHide(cl, n, f, i, hides[r][i]);
    }
  });
  m.clips.push(cl);
}
export {
  chunks,
  detect,
  drv,
  id,
  list,
  parse,
  title,
  unpack
};
