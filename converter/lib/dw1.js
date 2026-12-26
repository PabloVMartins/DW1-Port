// Digimon World: models (MMD), skeletons and animations. Format from Operation-Decoded/DW1ModelConverter (MIT).
import { dv, ascii } from "./disc.js";
import { Model, loadTims, readTmd, addTmd, newClip, setTRS, psxQuat } from "./psx.js";
const V = {
  "SLUS_010.32": [1260356, 1232564, 1166944, 52],
  "SLPS_017.97": [1300548, 1291076, 1193856, 52],
  "SLPS_017.97a": [1297956, 1288484, 1191528, 52],
  "SLPM_804.02": [1304692, 1295148, 1197864, 52],
  "SLES_029.14": [1289228, 1280860, 1191380, 32],
  "SLES_034.34": [1289728, 1281360, 1191396, 32],
  "SLES_034.35": [1289688, 1281320, 1191276, 32],
  "SLES_034.36": [1292260, 1283892, 1191328, 32],
  "SLES_034.37": [1291028, 1282660, 1191328, 32]
};
const id = "dw1", title = "Digimon World 1";
const exeOf = (d) => {
  for (const k in V) {
    const f = d.files.get(k);
    if (f) return f;
  }
};
const detect = (d) => !!exeOf(d) && !!d.find(/CHDAT\/ALLTIM\.TIM$/);
async function list(disc) {
  const f = exeOf(disc), exe = await disc.file(f), v = dv(exe), key = f.name === "SLPS_017.97" && f.size === 712704 ? "SLPS_017.97a" : f.name, [no, po, so, ps] = V[key].map((x, i) => i < 3 ? x - 589824 : x);
  const tim = disc.find(/CHDAT\/ALLTIM\.TIM$/), out = [];
  for (let i = 0; i < 180; i++) {
    const file = ascii(exe, no + i * 8, 8), mmd = disc.find(new RegExp(`CHDAT/MMD${Math.floor(i / 30)}/${file.replace(/[^\w]/g, ".")}\\.MMD$`));
    if (!file || !mmd) continue;
    const pal = ps === 32, label = pal ? "" : ascii(exe, po + i * ps, 20), name = /^[\x20-\x7e]{2,}$/.test(label) ? label.trim() : file, bones = v.getInt32(po + i * ps + (pal ? 0 : 20), true), sk = v.getUint32(so + i * 4, true) - 2148073472;
    if (bones < 1 || bones > 64 || sk < 0 || sk + bones * 2 > exe.length) continue;
    const raw = async () => [await disc.file(mmd), exe.slice(sk, sk + bones * 2), await disc.read(tim.lba + i * 9, 18432)];
    out.push({ num: i, name, file, load: async () => parse(name, ...await raw()), raw });
  }
  return out;
}
function parse(name, b, sk, tim) {
  const m = new Model(name), v = dv(b), objs = readTmd(b, v.getUint32(0, true)), n = sk.length / 2;
  loadTims(m.vram, tim);
  for (let i = 0; i < n; i++) {
    const p = sk[i * 2 + 1];
    m.bones.push({ parent: p < i ? p : -1 });
    if (sk[i * 2] !== 255 && objs[sk[i * 2]]) addTmd(m, i, objs[sk[i * 2]]);
  }
  const page = Math.min(...m.mats.filter((x) => x.tpage != null).map((x) => x.tpage & 31)), px = (page & 15) * 64, py = (page >> 4) * 256;
  const base = v.getUint32(4, true), cnt = v.getUint32(base, true) / 4;
  if (cnt > 256) throw new Error("MMD: invalid animation table");
  for (let i = 0; i < cnt; i++) {
    const o = v.getUint32(base + i * 4, true);
    if (o) try {
      m.clips.push(anim(b, v, base + o, n, i, px, py));
    } catch (e) {
      m.warn.push(`Animation ${i}: ${e.message}`);
    }
  }
  return m;
}
function anim(b, v, o, n, i, px, py) {
  let fc = v.getUint16(o, true);
  const sc = fc & 32768;
  fc &= 32767;
  o += 2;
  const val = new Float64Array(n * 9), mom = new Float64Array(n * 9);
  for (let k = 0; k < 3; k++) val[k] = 4096;
  for (let j = 1; j < n; j++) for (let k = 0; k < 9; k++) {
    if (k < 3 && !sc) val[j * 9 + k] = 4096;
    else {
      val[j * 9 + k] = v.getInt16(o, true);
      o += 2;
    }
  }
  const ins = [];
  for (; ; ) {
    const w = v.getUint16(o, true);
    o += 2;
    if (!w) break;
    const op = w >> 12, t = w & 4095;
    if (op === 0) {
      const e = [];
      while (v.getUint16(o, true) & 32768) {
        const h = v.getUint16(o, true), s = v.getUint16(o + 2, true);
        o += 4;
        for (let k = 8; k >= 0; k--) if (h >> 6 & 1 << k) {
          e.push([(h & 63) * 9 + 8 - k, v.getInt16(o, true) / (s || 1)]);
          o += 2;
        }
      }
      ins.push({ op, t, e });
    } else if (op === 1) ins.push({ op, n: w & 255 });
    else if (op === 2) {
      ins.push({ op, t, to: v.getUint16(o, true) });
      o += 2;
    } else if (op === 3) {
      ins.push({ op, t, r: [...b.subarray(o, o + 6)] });
      o += 6;
    } else if (op === 4) {
      ins.push({ op, t, s: [b[o], b[o + 1]] });
      o += 2;
    } else throw new Error(`unknown instruction ${op}`);
  }
  const rows = [], events = [];
  let f = 1, ip = 0, back = 0, lc = 0, loop = -1, loopEnd = -1;
  const at = /* @__PURE__ */ new Map();
  while (f <= fc && rows.length < 6e3) {
    for (; ip < ins.length; ip++) {
      const x = ins[ip];
      if (x.op === 1) {
        back = ip;
        lc = x.n;
        continue;
      }
      if (x.t !== f) break;
      if (x.op === 0) for (const [k, d] of x.e) {
        if (k < mom.length) mom[k] = d;
      }
      else if (x.op === 3) events.push({ t: rows.length, type: "tex", sx: px + x.r[1], sy: py + x.r[0], h: x.r[2], w: x.r[3], dx: px + x.r[5], dy: py + x.r[4] });
      else if (x.op === 4) events.push({ t: rows.length, type: "som", som: x.s[0], vab: x.s[1] });
      else if (x.op === 2) {
        if (lc === 255 || lc === 0) {
          loop = at.get(x.to) ?? 0;
          loopEnd = rows.length;
        } else if (--lc) {
          f = x.to;
          ip = back;
        }
      }
    }
    if (!at.has(f)) at.set(f, rows.length);
    rows.push(val.slice());
    for (let k = 0; k < val.length; k++) val[k] += mom[k];
    f++;
  }
  const c = newClip({ id: i, name: `Animation ${i}`, fps: 20, loop, loopEnd, events, raw: at }, rows.length, n);
  rows.forEach((r, k) => {
    for (let j = 0; j < n; j++) {
      const a = r.subarray(j * 9, j * 9 + 9);
      setTRS(c, n, k, j, [a[6], a[7], a[8]], psxQuat(a[3], a[4], a[5], "XYZ"), [a[0] / 4096, a[1] / 4096, a[2] / 4096]);
    }
  });
  return c;
}
export {
  detect,
  id,
  list,
  parse,
  title
};
