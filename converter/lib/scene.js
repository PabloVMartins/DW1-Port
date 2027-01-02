// An attack of Digital Card Battle as a finisher of the port. The two scripts of the attack (the one of the attacker and the one of the
// target) are run here, 60 frames a second, and what they show in each frame goes to finisher.bin, which src/platform/finishers.c plays.
// Formats and logic from ReGame-Labs/dcb_decomp; here there is
// only what the attacks in use need, and anything else is an error.
import { drv, chunks, unpack, parse } from "./dcb.js";
const MODEL = 0, ANIM = 1, SCRIPT = 2, SPRITE = 3, TIM = 5, VAB = 8, TURN = Math.PI / 2048;
const view = (b) => new DataView(b.buffer, b.byteOffset, b.byteLength), s16 = (v) => v << 16 >> 16;
const div = (a, b) => b ? Math.trunc(a / b) | 0 : 0, sin = (a) => Math.sin(a * TURN), cos = (a) => Math.cos(a * TURN);

/* the registers of a script that an effect takes */
const R = {};
for (const [at, names] of [[0x5C, "count"], [0x80, "rate"], [0xA4, "r0 g0 b0 r1 g1 b1 r2 g2 b2"], [0xEC, "brightness"], [0x104, "innerRadius outerRadius innerZ outerZ midPercent"], [0x120, "variant"], [0x128, "flags primKind"],
  [0x190, "pattern zOffset spin kind"], [0x65C, "pos.x pos.y pos.z pos2.x pos2.y pos2.z moveSpeed moveAccel rot.x rot.y rot.z rot2.x rot2.y rot2.z rotAccel.x rotAccel.y rotAccel.z scale.x scale.y scale.z scale2.x scale2.y scale2.z scaleStep.x scaleStep.y scaleStep.z " +
  "hitRadius period fadeMode speed mode wavePhase waveAmplitude waveFreq target id anim vramSlot modelTexAnimId source spreadY spreadX length frames speedRange reverse streakCount endLength flipX flipY r457 useOrigin allBones"]])
  names.split(" ").forEach((n, i) => { R[n] = at / 4 + i; });

const mul = (a, b) => [0, 1, 2].flatMap((r) => [0, 1, 2].map((c) => a[r * 3] * b[c] + a[r * 3 + 1] * b[c + 3] + a[r * 3 + 2] * b[c + 6]));
const at = (m, p, v) => [0, 1, 2].map((r) => m[r * 3] * v[0] + m[r * 3 + 1] * v[1] + m[r * 3 + 2] * v[2] + p[r]);
function turn(x, y, z, yxz) {
  const a = cos(x), b = sin(x), c = cos(y), d = sin(y), e = cos(z), f = sin(z);
  return yxz ? [c * e + d * b * f, d * b * e - c * f, d * a, a * f, a * e, -b, c * b * f - d * e, d * f + c * b * e, c * a]
    : [c * e, -c * f, d, a * f + b * d * e, a * e - b * d * f, -b * c, b * f - a * d * e, b * e + a * d * f, a * c];
}
const scaled = (m, s) => m.map((v, i) => v * s[i % 3] / 4096);

function decode(b) {
  const v = view(b), out = new Map(), size = Math.min(v.getUint32(8, true), b.length), u16 = (o) => v.getUint16(o, true);
  for (let o = 16; o < size;) {
    const op = u16(o), a = u16(o + 2), from = o - 16;
    let x = [], n = 4;
    if (op === 7 || op === 9) { x = [u16(o + 4), u16(o + 6), v.getInt32(o + 8, true)]; n = 12; }
    else if (op === 5) { x = [v.getInt32(o + 4, true)]; n = 8; }
    else if (op >= 10 && op <= 14) for (let i = 0; i < op - 10; i++, n += 4) x.push([u16(o + n), u16(o + n + 2)]);
    else throw new Error(`script: command ${op}`);
    o += n + 3 & ~3;
    out.set(from, { op, a, x, next: o - 16 });
  }
  return out;
}

/* ---- the effects: tick(show) hands over what it draws in this frame ---- */
class Effect {                                                    // effect_object.c
  constructor(run) {
    const g = (n) => run.r[R[n]], v = (n) => ["x", "y", "z"].map((a) => g(`${n}.${a}`));
    Object.assign(this, { rand: run.rand, p: v("pos").map(s16), q: v("pos2").map(s16), rot0: v("rot").map(s16), drot: v("rot2").map(s16), arot: v("rotAccel").map(s16), s0: v("scale"), s1: v("scale2"), ds: v("scaleStep"), t: 0, count: 0, fade: 0, b: s16(g("brightness")) });
    for (const n of ["moveSpeed", "moveAccel", "period", "fadeMode", "speed", "mode", "wavePhase", "waveAmplitude", "waveFreq", "target"]) this[n] = s16(g(n));
    const on = this.target, source = s16(g("source"));
    if (![0, 57, 69, 70, 72].includes(this.mode) || on >= 0 && source !== -1 && (source || !run.head || on && run.head.length < 2)) throw new Error(`script: movement ${this.mode}`);
    // what it hangs from: nothing, another effect, or the body of the attacker
    if (on >= 0) this.parent = source ? run.fx[on].e : { frame: () => run.head(run.f, on) };
    const d = this.q.map((x, i) => x - this.p[i]), n = Math.hypot(...d);
    this.dir = d.map((x) => n ? x / n : 0); this.way = n;
    this.pos = [...this.p]; this.rot = [...this.rot0]; this.scale = [...this.s0];
  }
  move() {                                                        // modes 0 and 69: still, 57: straight to the second place and no further, 70: straight, 72: straight and swaying; then all of them fade away
    const { t, mode: m } = this;
    for (let i = 0; i < 3; i++) {
      const s = this.ds[i] * t + this.s0[i];
      if (this.scale[i] !== this.s1[i]) this.scale[i] = this.ds[i] >= 0 ? Math.min(s, this.s1[i]) : Math.max(s, this.s1[i]);
      this.rot[i] = this.rot0[i] + this.drot[i] * t + div(this.arot[i] * t * t, 64);
    }
    const go = this.moveSpeed * t + this.moveAccel * t * t, far = m === 69 || !m ? 0 : m === 57 ? Math.min(go, this.way) : go;
    this.pos = this.p.map((p, i) => Math.floor(p + far * this.dir[i]));
    if (m === 72) this.pos[0] += Math.floor(this.waveAmplitude * 4 * sin((this.wavePhase + this.moveSpeed * t) * this.waveFreq));
    this.t++;
    if (this.period && !this.ended && this.period < this.count++) { this.ended = 1; this.fadeMode = 2; this.speed = -Math.abs(this.speed); }
  }
  // its axes and its place in the world, also when it hangs from something
  frame() {
    const m = scaled(turn(...this.rot), this.scale), o = this.parent?.frame();
    return o ? { m: mul(o.m, m), pos: at(o.m, o.pos, this.pos) } : { m, pos: this.pos };
  }
  glow() {
    let b = this.b;
    if (this.fadeMode === 1) b = this.scale[0] > 4096 ? 256 - (this.scale[0] - 4096) / 16 : this.scale[0] / 16;
    else if (this.fadeMode === 4) { b += this.fade ? -this.speed : this.speed; if (b > 256) this.fade = 1; else if (b < 0) this.fade = 0; }
    else if (this.fadeMode === 2) b += this.speed;
    else if (this.fadeMode === 3) { if (!this.fade) { b += this.speed; if (b > 256) { b = 256; this.fade = 1; } } else if (this.fade === 1) { b -= this.speed; if (b < 0) { b = 0; this.fade = 2; } } }
    else if (this.fadeMode && this.fadeMode !== 5) throw new Error(`script: fade ${this.fadeMode}`);      // 5: as bright as it began, until its period ends
    return this.b = Math.max(0, Math.min(256, b));
  }
}
const color = (run, i) => ["r", "g", "b"].map((c) => run.r[R[c + i]] & 255);
class Ring extends Effect {
  constructor(run) {
    super(run);
    const g = (n) => s16(run.r[R[n]]), [i, o, iz, oz, m] = ["innerRadius", "outerRadius", "innerZ", "outerZ", "midPercent"].map(g);
    if (g("primKind") !== 9 || iz || oz) throw new Error("script: kind of ring");
    this.face = g("flags") & 1;
    this.shape = run.out.ring([g("count"), i, i + div((o - i) * m, 100), o, ...[0, 1, 2].flatMap((k) => color(run, k))]);
  }
  tick(show) { this.move(); if (this.glow()) show({ kind: 1, face: this.face, what: this.shape, b: this.b, pos: this.frame().pos, rot: this.rot, scale: this.scale[0], tall: this.scale[1] }); }
}
class Sprite extends Effect {
  constructor(run) {
    super(run);
    this.face = run.r[R.r457] === 0 ? 1 : 0;
    this.sheet = run.sprites[run.r[R.id]];
    if (!this.sheet || run.r[R.flipX] || run.r[R.flipY] || run.r[R.useOrigin]) throw new Error("script: kind of sprite");
    this.i = 0; this.timer = -1;
  }
  tick(show) {
    if (!this.glow()) return;
    this.move();
    const s = this.sheet;
    if (this.i < 0) return;
    if (++this.timer >= s.ticks[this.i]) { this.timer -= s.ticks[this.i]; if (++this.i >= s.ticks.length && (this.i = s.loop) < 0) return; }
    show({ kind: 0, face: this.face, what: s.first + this.i, b: this.b, pos: this.pos, rot: this.rot, scale: this.scale[0], tall: this.scale[1] });
  }
}
class Streaks extends Effect {                                    // effect_prims.c
  constructor(run) {
    super(run);
    const g = (n) => s16(run.r[R[n]]), sx = g("spreadX") || 1, sy = g("spreadY") || 1;
    if (g("flags") || g("spin") || g("kind") || g("endLength") || g("reverse") || g("zOffset") || g("pattern")) throw new Error("script: kind of streaks");
    this.frames = Math.max(1, g("frames")); this.length = g("length"); this.frame = 0;
    this.from = color(run, 0); this.step = color(run, 1).map((v, i) => div(v - this.from[i], this.frames));
    this.parts = Array.from({ length: g("streakCount") }, () => { const speed = this.rand(Math.max(1, g("speedRange"))) + 1, y = this.rand(sx) - (sx >> 1); return { speed, m: turn(this.rand(sy) - (sy >> 1), y, 0) }; });
  }
  tick(show) {
    this.move();
    const n = this.frames, limit = div(this.period + n - 1, n) * n, m = scaled(turn(...this.rot), this.scale);
    this.parts.forEach((p, i) => {
      let f = this.frame + i;
      if (f >= limit) return;
      f %= n;
      const w = mul(m, p.m), z = p.speed * f, c = this.from.map((v, k) => v + this.step[k] * f & 255);
      show({ kind: 2, a: at(w, this.pos, [0, 0, z]), z: at(w, this.pos, [0, 0, z + this.length]), c });
    });
    this.frame++;
  }
}
// one key for models without a movement: 32 pieces at rest, one after the other (turn, hidden, place, 0, size, 0)
const STILL = (() => { const b = new Uint8Array(776), v = view(b); v.setUint32(0, 1, true); v.setInt16(4, 1, true); for (let i = 0; i < 32; i++) for (let j = 8; j < 11; j++) v.setInt16(8 + i * 24 + j * 2, 4096, true); return b; })();
class Mesh extends Effect {                                       // sug_model_effect.c, model_anim.c
  constructor(run) {
    super(run);
    const id = run.r[R.id], still = s16(run.r[R.anim]) < 0, a = still ? STILL : run.pak.find((c) => c.t === ANIM && c.s === id).b, v = view(a);
    if (run.r[R.allBones] || run.r[R.modelTexAnimId] >= 0) throw new Error("script: kind of model");
    // the effects have their keys as they are, the Digimon compressed
    this.keys = a.length === 4 + 772 * v.getUint32(0, true) ? v : view(unpack(a));
    this.mesh = run.out.mesh(run.pak, id, run.moved);
    this.still = still;
    this.n = this.mesh.rest.length;
    this.k = 0; this.now = this.key(0); this.on = false;
    this.next(true);
  }
  key(k) { const o = 4 + k * 772, g = (i, j) => this.keys.getInt16(o + 4 + i * 24 + j * 2, true); return { frames: Math.max(1, this.keys.getInt16(o, true)), v: Array.from({ length: this.n }, (_, i) => [0, 1, 2, 4, 5, 6, 8, 9, 10].map((j) => g(i, j))), hide: Array.from({ length: this.n }, (_, i) => g(i, 3)) }; }
  next(begin) {                                                   // the pieces go straight from one key to the next
    if (this.k < 0) { this.timer = -1; return; }
    const key = this.key(this.k), count = this.keys.getUint32(0, true);
    this.k = !begin && this.k + 1 < count ? this.k + 1 : begin && count > 1 ? 1 : -1;
    this.timer = key.frames; this.hide = key.hide;
    this.vel = key.v.map((b, i) => b.map((x, j) => (x - this.now.v[i][j]) / key.frames));
  }
  tick(show) {
    if (this.on && this.timer >= 0 && !this.still) { if (--this.timer <= 0) this.next(false); if (this.timer >= 0) this.now.v = this.now.v.map((b, i) => b.map((x, j) => x + this.vel[i][j])); }
    this.on = true;
    const b = this.glow();
    this.move();
    if (!b || this.timer < 0) return;                              // at the end of its movement it is out of the picture
    const all = this.parent && this.frame();
    this.mesh.rest.forEach((rest, i) => {
      if (this.hide[i]) return;
      if (all) { show({ kind: 4, what: this.mesh.first + i, b, m: all.m, pos: at(all.m, all.pos, rest), slot: this.slot }); return; }
      const v = this.now.v[i], m = mul(turn(...this.rot), scaled(turn(v[0], v[1], v[2], true), v.slice(6)));
      show({ kind: 4, what: this.mesh.first + i, b, m, pos: at(turn(...this.rot), this.pos, [0, 1, 2].map((k) => v[3 + k] + rest[k])), slot: this.slot });
    });
  }
}
const KINDS = { 13: Ring, 15: Mesh, 16: Sprite, 17: Streaks };

/* one script, from the first frame to the last thing it shows; frames[f] = what is drawn, sounds = [frame, voice, sound] */
class Run {
  constructor(out, code, pak, rand, frames, models, { head, skip = [] } = {}) {
    Object.assign(this, { models, head, skip_: skip, out, code: decode(code), pak, rand, pc: 0, wait: 0, r: new Int32Array(0x1CC), fx: [], sprites: {}, frames: [], sounds: [], moved: {} });
    this.step();
    for (let f = 0; f < frames; f++) {
      const list = [];
      this.r[0] = 1; this.f = f;
      if (!this.over) this.step();
      for (const e of this.fx) if (e?.on) e.e.tick((x) => list.push(x));
      this.frames.push(list);
    }
  }
  step() {
    if (this.wait) { this.wait--; return; }
    const r = this.r;
    for (let left = 200000; left--;) {
      const c = this.code.get(this.pc);
      if (!c) { this.over = true; return; }
      const { op, a, x } = c, skip = this.skip;
      this.skip = false; this.pc = c.next;
      if (skip) { this.skip = op === 9; continue; }
      const v = x[1] ? r[x[2]] : x[2], o = r[a];
      if (op === 5) this.pc = x[0];
      else if (op === 7) r[a] = [() => v, () => o + v, () => o - v, () => Math.imul(o, v), () => div(o, v), () => v ? o % v : 0, () => this.rand(v + 1)][x[0]]();
      else if (op === 9) this.skip = [o === v, o <= v, o < v, o !== v, o > v, o >= v][x[0]];
      else if (this.event(op * 100 + a, x.map(([reg, n]) => s16(reg ? r[n] : n)))) return;
    }
    throw new Error("script: endless loop");
  }
  event(id, x) {
    switch (id) {
      case 1110: if (!this.free) { if (this.r[0] !== -1) return false; this.free = true; } this.wait = Math.max(0, x[0] - 1); return true;
      case 1108: if (this.fx[x[0]]) this.fx[x[0]].on = true; return false;
      case 1109: if (this.fx[x[0]]) this.fx[x[0]].on = false; return false;
      case 1103: this.sounds.push([this.f, this.sounds.length % 4, x[0]]); return false;      // without a voice of its own
      case 1201: this.r[1] = div(Math.round(sin(x[1]) * 4096) * x[0], 4096); return false;
      case 1202: this.r[1] = div(Math.round(cos(x[1]) * 4096) * x[0], 4096); return false;
      case 1007: case 1008: return false;                         // the movement of the Digimon stops and goes on
      case 1203: this.sounds.push([this.f, x[0], x[1]]); return false;
      case 1200: if (x[1] === 3) return false;                    // the light of the scene: the one of the game stays
        if (x[1] === 0) return false;                             // the picture turning white: left out, it hides the battle
        if (x[1] === 15 && !this.models) return false;
        if (this.skip_.includes(x[0])) return false;
        if (!KINDS[x[1]]) throw new Error(`script: effect ${x[1]}`);
        this.fx[x[0]] = { e: new KINDS[x[1]](this), on: false }; this.fx[x[0]].e.slot = x[0]; return false;
      case 1300: this.sprites[x[0]] = this.out.sheet(this.pak, x[0]); return false;
      case 1100: case 1102: case 1114: case 1116: return false;   // textures of the Digimon, its animation, the camera
    }
    throw new Error(`script: event ${id}`);
  }
}

/* ---- what is drawn: the pictures go to two pages of 64x256 (4 bits), the palettes to a corner of the second one ---- */
const PALETTES = [112, 0];
function tims(b) {
  const v = view(b), out = [];
  for (let o = 0; o + 20 <= b.length && v.getUint32(o, true) === 16;) {
    const flags = v.getUint32(o + 4, true), k = [];
    if (flags !== 8) throw new Error("texture: 16 colors expected");
    o += 8;
    for (let i = 0; i < 2; i++) { const [x, y, w, h] = [4, 6, 8, 10].map((p) => v.getUint16(o + p, true)); k.push({ x, y, w, h, px: b.slice(o + 12, o + 12 + w * h * 2) }); o += v.getUint32(o, true); }
    out.push({ clut: k[0], img: k[1] });
  }
  return out;
}
class Out {
  constructor() { Object.assign(this, { images: [], pieces: [], sprites: [], rings: [], rows: 0, room: [], taken: [] }); }
  // returns how the place of a texel and of a palette change: [page, dv, first palette]
  texture(b, y) {
    const same = this.taken.find((t) => t.b.length === b.length && t.b.every((x, i) => x === b[i]));
    if (same) return same.r;
    const [{ clut, img }] = tims(b), w = img.w, free = (x, v) => v + img.h <= 256 && x % 64 + w <= 64 && (x < 64 || v >= 128 || w <= 48) && !this.room.some((r) => r.x === x && v < r.y + r.h && r.y < v + img.h);
    let spot = (w <= 48 ? [[64, 0], [64, 56]] : [[0, 0], [0, 128], [64, 128]]).find(([x, v]) => (v & 127) + img.h <= 128 && !this.room.some((r) => r.x === x && v < r.y + r.h && r.y < v + img.h));
    for (let i = 0; !spot && i < 512; i++) if (free(i >> 8 ? 64 : 0, i & 255)) spot = [i >> 8 ? 64 : 0, i & 255];
    if (!spot) throw new Error("no room for the textures");
    this.room.push({ x: spot[0], y: spot[1], h: img.h });
    this.images.push({ x: spot[0], y: spot[1], w, h: img.h, px: img.px }, { x: PALETTES[0], y: PALETTES[1] + this.rows, w: 16, h: clut.h, px: clut.px });
    this.rows += clut.h;
    if (PALETTES[1] + this.rows > 128) throw new Error("no room for the palettes");
    const r = { page: spot[0] / 64, dv: spot[1] - img.y, row: this.rows - clut.h, y: clut.y };
    this.taken.push({ b, r });
    return r;
  }
  sheet(pak, id) {
    const b = pak.find((c) => c.t === SPRITE && c.s === id).b, v = view(b), tex = this.texture(pak.find((c) => c.t === TIM && c.s === id).b), n = v.getInt32(20, true), first = this.sprites.length, ticks = [];
    for (let i = 0, o = 36; i < n; i++, o += 20) {
      const [u0, u1, v0, v1] = [4, 5, 6, 7].map((k) => b[o + k]);
      ticks.push(v.getInt32(o, true));
      this.sprites.push([u0, u1, v0 + tex.dv, v1 + tex.dv, v.getInt16(o + 8, true), v.getInt16(o + 10, true), v.getInt16(o + 12, true), b[o + 14], tex.row + b[o + 15], tex.page]);
    }
    return { first, ticks, loop: v.getInt8(24) };
  }
  ring(r) { this.rings.push(r); return this.rings.length - 1; }
  mesh(pak, id) {
    const own = pak.filter((c) => c.s === id && (c.t === MODEL || c.t === TIM)), m = parse("", own), tex = this.texture(own.find((c) => c.t === TIM).b), first = this.pieces.length;
    m.bones.forEach((_, i) => this.pieces.push(m.tris.filter((t) => t.b === i).map((t) => {
      if (!t.uv) throw new Error("mesh: a triangle without a texture");
      return { p: t.p, uv: t.uv.map(([u, v]) => [u, v + tex.dv]), row: (m.mats[t.m].clut >> 6) - tex.y + tex.row, page: tex.page, blend: m.mats[t.m].abr + 1, c: t.p.map((_2, k) => lit(t.c?.[k] || [128, 128, 128], t.n?.[k])) };
    })));
    if (m.bones.some((b) => b.parent >= 0)) throw new Error("mesh: loose pieces expected");
    return { first, rest: m.rest };
  }
}
// the two lights of the duel, fixed to the model
function lit(c, n) {
  if (!n) return c;
  const s = [[0, -4096, -1500], [0, 4096, -2000]].map((d) => Math.max(0, (d[0] * n[0] + d[1] * n[1] + d[2] * n[2]) / 4096));
  return c.map((v, k) => Math.min(255, v * Math.min(8, [0.1875, 0.1875, 0.25][k] + s[0] + s[1] * 1500 / 4096) | 0));
}

/* ---- the sounds of the duel (SE0.PAK), a VAB: number = program * 16 + tone ---- */
function sound(pak, number) {
  const head = pak.find((c) => c.b[0] === 112 && c.b[1] === 66).b, body = pak.find((c) => c.t === VAB).b, v = view(head), F = [[0, 0], [60, 0], [115, -52], [98, -55], [122, -60]];
  let block = 0;
  for (let p = 0; p < number >> 4; p++) if (head[32 + p * 16]) block++;
  const o = 2080 + block * 512 + (number & 15) * 32, sizes = 2080 + v.getUint16(18, true) * 512, vag = v.getInt16(o + 22, true);
  if (!head[32 + (number >> 4) * 16] || vag < 1) throw new Error(`sound ${number} is not in the bank`);
  let from = 0;
  for (let i = 0; i < vag; i++) from += v.getUint16(sizes + i * 2, true) * 8;
  const pcm = [];
  let a = 0, b = 0;
  for (let q = from; q + 16 <= from + v.getUint16(sizes + vag * 2, true) * 8 && body[q + 1] !== 7; q += 16) {
    const [f, g] = F[Math.min(body[q] >> 4, 4)], shift = Math.min(body[q] & 15, 12);
    for (let i = 0; i < 28; i++) {
      const x = body[q + 2 + (i >> 1)] >> (i & 1) * 4 & 15, y = Math.max(-32768, Math.min(32767, ((x << 28 >> 28) << 12 >> shift) + (a * f + b * g >> 6)));
      pcm.push(y); b = a; a = y;
    }
    if (body[q + 1] & 1) break;
  }
  return { pcm, rate: Math.round(44100 * 2 ** ((60 - head[o + 4] + (Math.min(head[o + 5], 127) + 60 + (number & 15)) / 128) / 12)), volume: head[o + 2] };
}

/* `join`: frame of the attacker's script on which the target's one starts; `last`: frame of it on which all is over;
   `from`: frame of the whole on which the animation of the attacker starts; `strike`: frame of the target's script on which it is hit.
   In the disc the models leap past the camera and come back, in the script of the target, from another side. Here the battle has only one
   picture, so each one goes straight from where it is to the target: `leaps` = [first frame, frame of the hit, x, y from the middle of
   the target] for each model. `splash` = how much further away the sprites of the attacker's script are; `burst` = how much nearer the ones of the target's, which
   in the disc is hit from behind.
   For things that are not fish: `stiff`: they do not swim, fly in a straight line, and what is stretched in the disc is stretched here;
   `leaping` and `trails`: slots of the script of the attacker with what flies, one for each of `leaps`, and with what each one draws
   behind it; `skip`: slots of the script of the target left out (there they arrive a second time); `without`: the same for the script of the
   attacker; `head(frame, bone)`: place and axes of the body of the attacker, for what hangs from it (without `bone`, only of its first one); `late`: nothing of the attacker's script is seen before the first thing flies; `lower`: how much
   lower than in the disc it is then; `drop`: the same for the sprites of the script of the target; `both`: the models
   are seen from behind too; `front`: how far ahead of its own middle what flies is drawn: with it, it stops in front of the target and
   does not go past it; `stay`: frames that it stays there before it goes away */
export async function scene(dcb, { model, cast, hit, from, join, last, strike, leaps, splash, burst, stiff, leaping, trails, skip, without, late, lower = 0, drop = 0, both, front = 0, stay = 0, head }) {
  const drive = (n) => drv(dcb.disc, dcb.disc.find(new RegExp(`(^|/)${n}\\.DRV$`))), pak = async (d, n) => chunks(await [...d].find(([k]) => k === n)[1].get());
  const E = await drive("E"), body = await pak(await drive("F"), `${String(model).padStart(3, "0")}.PAK`), bank = await pak(await drive("A"), "SE0.PAK");
  const out = new Out();
  let seed = 1;
  const rand = (n) => { seed = Math.imul(seed, 1103515245) + 12345 | 0; n = Math.abs(n); return n ? (seed >>> 16 & 32767) % n : 0; };
  const script = async (n, frames, models, more) => new Run(out, body.find((c) => c.t === SCRIPT && c.s === n).b, await pak(E, `${n}.PAK`), rand, frames, models, more);
  const one = await script(cast, join + 40, true, { head, skip: without }), two = await script(hit, last, !!stiff, { skip }), frames = Array.from({ length: join + last }, () => []);
  // the pool fades while the target is hit: in the original the picture simply changes
  const GONE = 5, TAIL = -100, still = leaps.map(([f], i) => one.frames[f - 1].find((x) => x.kind === 4 && (leaping ? x.slot === leaping[i] : x.what === i)));
  if (front) for (const i of new Set(still.map((x) => x.what))) out.pieces[i].forEach((t) => { t.p = t.p.map(([x, y, z]) => [x, y, z + front]); });
  if (both) out.pieces = out.pieces.map((p) => [...p, ...p.map((t) => ({ ...t, p: [...t.p].reverse(), uv: [...t.uv].reverse(), c: [...t.c].reverse() }))]);
  leaps.forEach(([a, b, x, y], i) => {
    for (let f = a; f < b + stay + GONE; f++) {                           // it grows a little on the way and goes into the target
      const u = Math.min(1, (f - a + 1) / (b - a)), m = still[i].m, size = Math.hypot(m[0], m[3], m[6]) * (1 + 0.3 * u) * (f < b + stay ? 1 : 1 - (f - b - stay) / GONE);
      const v = [still[i].pos[0], still[i].pos[1] + lower, still[i].pos[2] - front * Math.hypot(m[0], m[3], m[6]), size * 4096, x, y, u * 4096, ...[2, 5, 8].map((k) => -m[k] / Math.hypot(m[2], m[5], m[8]) * 4096)];
      frames[f].push({ kind: 3, side: 0, what: still[i].what, v });
      const tail = trails && one.frames[f].find((e) => e.kind === 4 && e.slot === trails[i]);
      if (tail) { const long = (e, k) => Math.hypot(e.m[k], e.m[k + 3], e.m[k + 6]); frames[f].push({ kind: 3, side: 0, what: tail.what, b: tail.b, v: [...v, long(tail, 2) / long(tail, 0) * 4096, TAIL] }); }
    }
  });
  one.frames.forEach((l, f) => l.forEach((x) => {
    if (late && f < leaps[0][0]) return;
    if (lower) x = { ...x, ...(x.pos && { pos: [x.pos[0], x.pos[1] + lower, x.pos[2]] }) };
    if (x.kind === 4 && (leaping ? [...leaping, ...trails].includes(x.slot) && f >= leaps[0][0] : f >= leaps[x.what][0])) return;
    if (x.kind === 0) x = { ...x, pos: [x.pos[0], x.pos[1], x.pos[2] - splash] };
    const k = f < join ? 1 : 1 - (f - join) / 40; frames[f].push({ ...x, side: 0, b: Math.round((x.b ?? 256) * k) });
  }));
  two.frames.forEach((l, f) => l.forEach((x) => frames[join + f].push({ ...x, ...(x.kind === 0 && { pos: [x.pos[0], x.pos[1] + drop, x.pos[2] - burst] }), side: 1 })));
  const heard = [...one.sounds, ...two.sounds.map(([f, v, n]) => [f + join, v, n])].filter(([f, v], i, all) => !all.some((o, j) => j > i && o[0] === f && o[1] === v)), numbers = [...new Set(heard.map((s) => s[2]))].sort((a, b) => a - b);
  const w = [], u8 = (...v) => v.forEach((x) => w.push(x & 255)), i16 = (...v) => v.forEach((x) => { x = Math.max(-32768, Math.min(65535, Math.round(x))); u8(x, x >> 8); }), i32 = (x) => i16(x & 65535, x >>> 16), even = () => { while (w.length & 3) w.push(0); };
  const S = numbers.map((n) => sound(bank, n));
  // DWF1, then: frames, start, hit, how many of each; the lists come in the same order
  u8(68, 87, 70, 49); i16(frames.length, from, join + strike, out.images.length, out.pieces.length, out.sprites.length, out.rings.length, S.length, heard.length, stiff ? 1 : 0);
  for (const g of out.images) { i16(g.x, g.y, g.w, g.h); u8(...g.px); even(); }
  for (const p of out.pieces) { i32(p.length); for (const t of p) { i16(...t.p.flat()); u8(...t.uv.flat(), t.page, t.row, ...t.c.flat(), t.blend); even(); } }
  for (const s of out.sprites) i16(...s);
  for (const r of out.rings) i16(...r);
  even();
  for (const s of S) { i32(s.pcm.length); i32(s.rate); i32(s.volume); i16(...s.pcm); even(); }
  for (const [f, v, n] of heard) i16(f, v, numbers.indexOf(n), 0);
  // an item: kind | side << 4 | faces the camera << 5, what, brightness, then 12 numbers
  for (const l of frames) {
    i32(l.length);
    for (const x of l) {
      u8(x.kind | x.side << 4 | (x.face || 0) << 5, x.what || 0); i16(x.b ?? 256);
      const v = x.kind === 4 ? [...x.pos, ...x.m.map((k) => k * 4096)] : x.kind === 2 ? [...x.a, ...x.z, ...x.c] : x.kind === 3 ? x.v : [...x.pos, ...x.rot, x.scale, ...(stiff ? [x.tall] : [])];
      i16(...v, ...Array(12 - v.length).fill(0));
    }
  }
  return Uint8Array.from(w);
}
