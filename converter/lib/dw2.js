// Digimon World 2 (USA): models and animations. Format from jype0/dw2_model_converter and emrah1818/dw2-mod-studio.
import { dv } from "./disc.js";
import { Model, decompose, newClip, setTRS, words } from "./psx.js";
// The executable has the table of the files of the disc: how many, where their sectors are and where their sizes are.
const EXE = "SLUS_011.93", FILES = 3675, SECTORS = 212884, SIZES = 227584;
const LISTS = [3257, 3258, 3259];     // files with the list of the Digimon: number, model and animations
const KINDS = "ABCDEFGHIJK";          // the animations of a Digimon are up to 11 files, each with one or more clips

async function list(disc) {
  const exe = await disc.file(disc.files.get(EXE)), x = dv(exe), seen = new Set(), out = [];
  const file = (i) => ({ lba: x.getUint32(SECTORS + i * 4, true), size: x.getUint16(SIZES + i * 2, true) * 2048 });
  const read = (i) => { const f = file(i); return disc.read(f.lba, f.size); };
  for (const l of LISTS) {
    const b = await read(l), v = dv(b);
    for (let r = v.getUint32(0, true); r + 40 <= b.length; r += 40) {
      const num = v.getUint16(r + 4, true) >> 1, model = v.getInt16(r + 6, true), anims = Array.from({ length: 11 }, (_, i) => v.getInt16(r + 8 + i * 2, true));
      if (!num) break;
      if (model <= 0 || model >= FILES || !file(model).size || seen.has(`${model}:${anims}`)) continue;
      seen.add(`${model}:${anims}`);
      out.push({ num, file: model, load: async () => {
        const a = [];
        for (const [i, n] of anims.entries()) if (n > 0 && file(n).size) a.push([i, await read(n)]);
        return parse(await read(model), a);
      } });
    }
  }
  return out;
}

function parse(b, anims) {
  const m = new Model("dw2"), v = dv(b), u = (o) => v.getUint32(o, true), tim = u(0), n = u(8);
  if (n < 1 || n > 256 || 12 + 16 * n > tim || u(tim) !== 16) throw new Error("invalid model");
  const img = tim + 8 + (u(tim + 4) & 8 ? u(tim + 8) : 0), w = v.getUint16(img + 8, true), h = v.getUint16(img + 10, true);
  if (w > 32 || h > 256) throw new Error("texture out of size");
  m.vram.put(0, 0, w, h, words(b, img + 12, w * h));
  // the skeleton is a list of depths
  const up = [];
  for (let i = 0; i < n; i++) {
    const d = u(12 + 12 * n + i * 4);
    if (d > up.length) throw new Error("invalid skeleton");
    m.bones.push({ parent: d ? up[d - 1] : -1 });
    up.length = d;
    up.push(i);
  }
  const vec = (o, i) => [6, 8, 10].map((k) => v.getInt16(o + k + i * 6, true));
  for (let i = 0; i < n; i++) {
    const V = u(12 + i * 4), N = u(12 + 4 * (n + i));
    let o = u(12 + 4 * (2 * n + i));
    // four lists: quads and triangles, each with and without transparency
    for (const [c, size, semi] of [[4, 20, 1], [4, 20, 0], [3, 16, 1], [3, 16, 0]]) {
      const count = u(o);
      if (count > 1e4) throw new Error("too many polygons");
      o += 4;
      for (let p = 0; p < count; p++, o += size) {
        const mat = m.mat(0, v.getUint16(o + 4 * c, true), semi ? v.getUint16(o + 4 * c + 2, true) >> 5 & 3 : -1);
        for (const t of c === 4 ? [[2, 1, 0], [1, 2, 3]] : [[2, 1, 0]]) m.tris.push({
          b: i, m: mat, c: null,
          p: t.map((k) => vec(V, b[o + k])),
          n: t.map((k) => vec(N, b[o + c + k]).map((x) => x / 4096)),
          uv: t.map((k) => [b[o + 2 * c + k * 2], b[o + 2 * c + k * 2 + 1]])
        });
      }
    }
  }
  for (const [i, a] of anims) clips(m, n, i, a);
  return m;
}

// a clip has, for each frame, the number of the matrix of each bone (3 x 3 and position); 254 = goes back, 255 = ends
function clips(m, n, kind, b) {
  const v = dv(b), u = (o) => v.getUint32(o, true), tab = 4 + 4 * n;
  for (let k = 0; ; k++) {
    const at = u(tab + k * 4);
    if (at === 1) break;
    if (!at) continue;
    let end = at + n, N = 1;
    for (; b[end] < 254; end += n) N++;
    if (end >= b.length) throw new Error("animation cut short");
    const c = newClip({ id: kind * 10 + k, name: KINDS[kind] + k, fps: 30, loop: b[end] === 254 ? Math.floor((b[end + 1] | b[end + 2] << 8) / n) : -1 }, N, n);
    for (let f = 0; f < N; f++) for (let i = 0; i < n; i++) {
      const o = u(4 + i * 4) + b[at + f * n + i] * 24, x = Array.from({ length: 12 }, (_, q) => v.getInt16(o + q * 2, true)), { q, s } = decompose(x.slice(0, 9).map((y) => y / 4096));
      setTRS(c, n, f, i, x.slice(9), q, s);
    }
    m.clips.push(c);
  }
}
export { list };
