// Reads files from a PS1 disc image (2352 or 2048 bytes per sector) without loading all of it.
class Disc {
  constructor(blob, name = "") {
    this.blob = blob;
    this.name = name;
    this.files = /* @__PURE__ */ new Map();
    this.cache = /* @__PURE__ */ new Map();
  }
  async bytes(at, len) {
    return new Uint8Array(await this.blob.slice(at, at + len).arrayBuffer());
  }
  static async open(blob, name) {
    const d = new Disc(blob, name), h = await d.bytes(0, 16), sync = h[0] === 0 && h[1] === 255 && h[10] === 255 && h[11] === 0;
    d.size = sync ? 2352 : 2048;
    d.count = Math.floor(blob.size / d.size);
    let pvd = await d.read(16, 2048);
    if (String.fromCharCode(...pvd.subarray(1, 6)) !== "CD001") throw new Error("no PS1 file system in this file");
    const v = new DataView(pvd.buffer, pvd.byteOffset);
    await d.walk(v.getUint32(158, true), v.getUint32(166, true), "", 0, /* @__PURE__ */ new Set());
    return d;
  }
  async read(lba, size) {
    const n = Math.ceil(size / 2048);
    if (lba < 0 || n <= 0 || lba + n > this.count) throw new Error(`Setor ${lba} fora da imagem`);
    const raw = await this.bytes(lba * this.size, n * this.size);
    if (this.size === 2048) return raw.slice(0, size);
    const out = new Uint8Array(n * 2048);
    for (let i = 0; i < n; i++) {
      const o = i * 2352, u = raw[o + 15] === 1 ? 16 : 24;
      out.set(raw.subarray(o + u, o + u + 2048), i * 2048);
    }
    return out.slice(0, size);
  }
  async walk(lba, size, prefix, depth, seen) {
    if (depth > 8 || seen.has(lba) || size > 4 << 20 || !size) return;
    seen.add(lba);
    let d;
    try {
      d = await this.read(lba, size);
    } catch {
      return;
    }
    const v = new DataView(d.buffer, d.byteOffset);
    for (let o = 0; o + 33 < d.length; ) {
      const len = d[o];
      if (!len) {
        o = (Math.floor(o / 2048) + 1) * 2048;
        continue;
      }
      const nl = d[o + 32], name = String.fromCharCode(...d.subarray(o + 33, o + 33 + nl)).split(";")[0];
      const at = v.getUint32(o + 2, true), sz = v.getUint32(o + 10, true), dir = d[o + 25] & 2;
      o += len;
      if (nl === 1 && name.charCodeAt(0) < 2) continue;
      const path = (prefix + name).toUpperCase();
      if (dir) await this.walk(at, sz, path + "/", depth + 1, seen);
      else this.files.set(path, { path, name: name.toUpperCase(), lba: at, size: sz });
    }
  }
  find(re) {
    for (const f of this.files.values()) if (re.test(f.path)) return f;
    return null;
  }
  async file(f) {
    return this.read(f.lba, f.size);
  }
}
const dv = (b) => new DataView(b.buffer, b.byteOffset, b.byteLength);
const ascii = (b, o, n) => {
  let s = "";
  for (let i = 0; i < n && b[o + i]; i++) s += String.fromCharCode(b[o + i]);
  return s;
};
export {
  Disc,
  ascii,
  dv
};
