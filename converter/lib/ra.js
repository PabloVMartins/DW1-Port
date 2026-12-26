// Digimon Rumble Arena: models and animations. Format from ReGame-Labs/dtbe_decomp (MIT).
import { unzlibSync } from "./inflate.js";
import { dv, ascii } from "./disc.js";
import { Model, loadTims, readTmd, addTmd, newClip, setTRS, qnorm } from "./psx.js";
const id = "ra", title = "Rumble Arena";
const CH = ["Agumon", "Gallantmon", "Gabumon", "Guilmon", "Magnadramon", "Imperialdramon", "Imperialdramon PM", "Impmon", "Beelzemon", "MetalGarurumon", "Omnimon", "Patamon", "Renamon", "Sakuyamon", "MegaGargomon", "Seraphimon", "Stingmon", "Gatomon", "Terriermon", "Veemon", "Wormmon", "WarGreymon", "Reapermon", "BlackWarGreymon"];
const detect = (d) => !!d.find(/(^|\/)A\.VFS$/);
const inflate = (b) => b[0] === 90 && b[1] === 80 && b[2] === 48 && b[3] === 48 ? unzlibSync(b.subarray(8), { out: new Uint8Array(dv(b).getInt32(4, true)) }) : b;
async function vfs(disc, f) {
  const h = await disc.read(f.lba, 16), v = dv(h);
  if (ascii(h, 0, 4) !== "VFS2") throw new Error("A.VFS not recognized");
  const n = v.getUint32(4, true), ds = v.getUint32(8, true), raw = await disc.read(f.lba + 1, (ds - 1) * 2048), t = unzlibSync(raw), tv = dv(t), out = /* @__PURE__ */ new Map();
  const ent = (i) => ({ at: tv.getUint32(i * 12, true), size: tv.getInt32(i * 12 + 4, true), name: ascii(t, n * 12 + tv.getUint16(i * 12 + 8, true), 128), fl: tv.getUint16(i * 12 + 10, true) });
  const walk = (e, pre, d) => {
    for (let i = 0; i < e.size; i++) {
      const x = ent(e.at / 12 + i);
      if (x.name === "." || x.name === "..") continue;
      if (x.fl & 2048) {
        if (d < 12) walk(x, pre + x.name + "/", d + 1);
      } else out.set((pre + x.name).toLowerCase(), async () => {
        const o = x.fl & 2047, b = await disc.read(f.lba + ds + x.at, o + x.size);
        return inflate(b.subarray(o));
      });
    }
  };
  walk(ent(0), "", 0);
  return out;
}
async function list(disc) {
  const fs = await vfs(disc, disc.find(/(^|\/)A\.VFS$/)), out = [];
  for (const k of fs.keys()) {
    const x = k.match(/^(.*chara\/)([^/]+)\.tmd$/);
    if (!x || !fs.has(x[1] + x[2] + ".mop")) continue;
    const p = x[1] + x[2], num = /^\d+$/.test(x[2]) ? +x[2] : 900 + out.length, name = CH[num] || `Modelo ${x[2]}`;
    out.push({ num, name, alias: [], file: p, load: async () => {
      const g = async (e) => fs.has(p + e) ? fs.get(p + e)() : null;
      return parse(name, await g(".tmd"), await g(".mop"), await g(".tim"), await g(".loop"));
    } });
  }
  return out.sort((a, b) => a.num - b.num);
}
function parse(name, tmd, mop, tim, lp) {
  const m = new Model(name), objs = readTmd(tmd), v = dv(mop), u = (o) => v.getUint32(o, true), n = u(4), par = u(8), ob = u(12), cc = u(16), cl = u(20), rot = u(24), sca = u(28), tra = u(32), [rm, ss, sm, ts, tm] = [38, 40, 42, 44, 46].map((o) => v.getUint16(o, true));
  if (n < 1 || n > 64 || cc > 512) throw new Error("invalid animations");
  if (tim) loadTims(m.vram, tim);
  const P = Array.from({ length: n }, (_, i) => v.getInt16(par + i * 2, true)), ord = [], vis = (i) => {
    if (ord.includes(i)) return;
    if (P[i] >= 0 && P[i] < n && P[i] !== i && ord.length <= n) vis(P[i]);
    ord.push(i);
  };
  P.forEach((_, i) => vis(i));
  const inv = P.map((_, i) => ord.indexOf(i));
  ord.forEach((s, i) => {
    m.bones.push({ parent: P[s] >= 0 && P[s] < n ? inv[P[s]] : -1 });
    const t = objs[v.getInt16(ob + s * 2, true)];
    if (t) addTmd(m, i, t);
  });
  const lv = lp && dv(lp);
  for (let c = 0; c < cc; c++) {
    const fc = v.getInt32(cl + c * 8, true), ks = u(cl + c * 8 + 4);
    if (fc <= 0) continue;
    if (ks + fc * n * 4 > mop.length) {
      m.warn.push(`Animation ${c}: cut`);
      continue;
    }
    const lf = lv && lp.length >= c * 4 + 4 ? [lv.getUint16(c * 4, true), lv.getUint16(c * 4 + 2, true)] : null, k = newClip({ id: c, name: `Animation ${c}`, fps: 30, loop: lf && lf[1] !== 1 && lf[0] < fc ? lf[0] : -1 }, fc, n);
    for (let f = 0; f < fc; f++) ord.forEach((s, i) => {
      let x = u(ks + (f * n + s) * 4);
      const r = rot + (x & rm) * 8;
      x >>>= ss;
      const z = sca + (x & sm) * 6;
      x >>>= ts;
      const t = tra + (x & tm) * 6, g = (o, q) => Array.from({ length: q }, (_, j) => v.getInt16(o + j * 2, true));
      setTRS(k, n, f, i, g(t, 3), qnorm(g(r, 4)), g(z, 3).map((y) => y / 4096));
    });
    m.clips.push(k);
  }
  return m;
}
export {
  CH,
  detect,
  id,
  list,
  parse,
  title,
  vfs
};
