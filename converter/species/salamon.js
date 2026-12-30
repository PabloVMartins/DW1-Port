// Salamon: model and part of the movements (standing, first attack, hit, defeat, victory) from Digital Card Battle. The rest are the
// ones of Patamon, whose skeleton has the same joints; the ears, the eyelids, the open mouths and the howl of the finisher are ours.
import { convert } from "../lib/own.js";
import { reorder } from "../lib/order.js";
import { joints } from "../lib/joints.js";
import * as A from "../lib/anim.js";
import { cut, steps, fitter } from "../lib/borrow.js";
import { ik } from "../lib/fix.js";
import { eyes } from "../lib/eyes.js";
import { mouths } from "../lib/mouths.js";
import { swing, picture, bytes, voice } from "../lib/soft.js";
import { FIGURES, PALETTE, ICON, TEXT } from "./salamon_assets.js";

// bones: 1 hips, 2 chest, 3 head, 4-5 and 6-7 ears, 8 collar, 9-11 and 12-14 front legs, 15-17 and 18-20 hind legs
const ORDER = [12, 0, 1, 2, 3, 4, 5, 19, 6, 7, 8, 9, 10, 11, 13, 14, 15, 16, 17, 18];
const MAP = TEXT.match(/^map = (.*)$/m)[1].trim().split(/\s+/).map(Number);
const PATAMON = 31, KOROMON = 2, SIZE = 0.8;       // SIZE: compared to Patamon
const EARS = [[4, 5], [6, 7]], FRONT = [[9, 10, 11], [12, 13, 14]], HIND = [[15, 16, 17], [18, 19, 20]];
const { ground, join } = fitter({ map: MAP, size: SIZE, tail: [], head: EARS.flat(), arms: FRONT, legs: HIND, hisLoose: [4, 5, 6, 7, 8, 9] });
const EYE = [16, 7, 28, 18], EYE_TRIANGLE = 91;       // place of the eye in its piece of texture; x and width in multiples of 4
const JOINTS = [[0, 1], [3, 4], [5, 6], [1, 8], [8, 9], [9, 10], [1, 11], [11, 12], [12, 13], [0, 14], [14, 15], [15, 16], [0, 17], [17, 18], [18, 19]];       // here counted from 0
const LIDS = { 20: 1, 28: 2, 36: 3 };                 // where Patamon has his sad, closed and smiling eyes
const OWN = [0, 40, 42, 43, 46, 53], HOWL = 22, HIT = 46;       // HOWL, HIT: frames of the finisher (finishers.c)

// The mouth: half of it, as the texture is mirrored. o: line, d: inside, t and l: tongue
const SMILE = 0, HAPPY = 1, SMALL = 2, WIDE = 3, SAD = 4;
const MOUTH = {
  box: [200, 0, 24, 20], room: [0, 68], palette: 11, erase: { colors: [0, 1, 6, 7], width: 16, rows: [1, 10] },
  colors: { o: [12, 7, 4, 4], d: [13, 11, 3, 6], t: [14, 25, 12, 16], l: [15, 29, 17, 20] },
  drawings: [
    { 3: "...........oo", 4: ".......oooodo", 5: "oooooooddddo", 6: "dddddddddddo", 7: "ddddddddddo", 8: "lllldddddo", 9: "tttttttdo", 10: "ttttttto", 11: "tttttoo", 12: "ooooo" },
    { 4: "ooo", 5: "dddo", 6: "ddddo", 7: "dddddo", 8: "lltddo", 9: "ttttto", 10: "tttto", 11: "oooo" },
    { 2: "....ooooo", 3: "oooodddddoo", 4: "dddddddddddo", 5: "dddddddddddo", 6: "ddddddddddddo", 7: "ddddddddddddo", 8: "ddddddddddddo", 9: "dddddddddddddo", 10: "dddddddddddddo", 11: "lllldddddddddo", 12: "tttttttddddddo", 13: "tttttttttddddo", 14: "tttttttttttddo", 15: "tttttttttttto", 16: "tttttttttto", 17: "ttttttoooo", 18: "oooooo" },
    { 5: "ooooo", 6: ".....ooo", 7: "........o" }
  ]
};
const HIS = { 6: WIDE, 10: HAPPY, 14: SAD, 18: SMILE, 22: SMILE };       // the mouths of Patamon
const PANT = [1, 14, 15, 16, 17, 18, 34], UPSET = [7, 13, 19, 40, 41, 43, 44];     // his mouth stays open the whole time; closed, it is not a smile
const TALK = {       // [frame, mouth]: eating (bites, then chews), first attack, howl
  8: [[1, SMILE], [5, SMALL], [7, WIDE], [14, SMALL], [17, SMILE], [20, SMALL], [23, SMILE], [26, SMALL], [29, SMILE], [34, SMALL], [36, WIDE], [39, SMALL], [41, SMILE], [43, SMALL], [44, WIDE], [47, SMALL], [49, HAPPY]],
  46: [[1, SMILE], [3, SMALL], [5, WIDE], [11, SMALL], [13, SMILE]],
  53: [[1, SMILE], [9, SMALL], [HOWL - 5, WIDE], [HIT + 2, SMALL], [HIT + 5, SMILE]]
};

const ease = (x) => { const t = Math.max(0, Math.min(1, x)); return t * t * (3 - 2 * t); };
const turn = (axis, a) => { const n = Math.hypot(...axis) || 1; return A.qm([...axis.map((x) => x / n * Math.sin(a / 2)), Math.cos(a / 2)]); };
const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];

// Patamon has wings there, so the ears are ours: they hang from the head whatever its slope, without going into the ground, and
// swing when it moves.
function hang(M, c, rest) {
  const o = { ...c, bytes: undefined, r: c.r.map((f) => f.map((x) => x.slice())) }, loose = { ...c, r: c.r.map((f) => f.map((x) => x.slice())) };
  for (const [a, b] of EARS) {
    swing(M, loose, [a, b], { gain: 0.006, most: 0.35, sway: 0.03 });
    const Re = A.rot(rest.r[1][a]), dir = A.ap(Re, rest.l[1][b]), side = Math.sign(dir[0]), need = [];
    const at = (f, k) => {
      const Q = A.world(M, c.r[f], c.l[f])[3].M, u = A.ap(Q, dir), n = Math.hypot(...u), out = A.ap(Q, [side, 0, 0]), l = Math.hypot(out[0], out[2]) || 1;
      const g = [0.42 * out[0] / l, 0.9, 0.42 * out[2] / l], axis = cross(u, g), angle = Math.atan2(Math.hypot(...axis), u.reduce((s, x, i) => s + x * g[i], 0));
      return A.mul(A.tr(Q), A.mul(turn(axis, Math.max(-1.2, Math.min(1.2, angle * k))), A.mul(Q, Re)));
    };
    const set = (r, f, k) => { r[a] = A.angles(A.mul(A.rot(loose.r[f][a]), at(f, k)), f > 1 ? o.r[f - 1][a] : rest.r[1][a], 1e-6); r[b] = A.angles(A.mul(A.rot(loose.r[f][b]), A.rot(rest.r[1][b])), rest.r[1][b], 1e-6); };
    const deep = (f, k) => {
      const r = c.r[f].slice();
      set(r, f, k);
      const W = A.world(M, r, c.l[f]);
      return Math.max(...[a, b].flatMap((e) => M.V[e].map((p) => A.ap(W[e].M, p)[1] + W[e].t[1])));
    };
    // 1: hangs straight down; 0: goes with the head; below 0, away from the ground
    for (let f = 1; f <= c.N; f++) { let k = 0.85; while (k > -1.2 && deep(f, k) > 3) k -= 0.15; need.push(k); }
    const low = need.map((_, i) => Math.min(...[-1, 0, 1].map((q) => need[i + q] ?? 9)));
    for (let f = 1; f <= c.N; f++) {
      const near = [-2, -1, 0, 1, 2].map((q) => low[Math.max(0, Math.min(c.N - 1, f - 1 + q))]);
      set(o.r[f], f, near.reduce((s, x) => s + x) / 5);
    }
    for (const p of c.loops) if (p.e <= c.N) for (const e of [a, b]) o.r[p.e][e] = o.r[p.s][e].slice();
  }
  return o;
}
// The finisher: she sits down, takes a breath and howls with the head up, trembling, until the sound reaches the target.
function howl(M, c, guard) {
  const o = { ...c, bytes: undefined, r: c.r.map((f) => f.map((x) => x.slice())) }, bend = (f, b, a) => { o.r[f][b] = A.angles(A.mul(A.rot(o.r[f][b]), turn([1, 0, 0], a)), o.r[f][b], 1e-6); };
  for (let f = 1; f <= c.N; f++) {
    const breath = ease((f - 9) / 6) * (1 - ease((f - 15) / 5)), up = ease((f - 15) / 5) * (1 - ease((f - HIT - 2) / 6)), shake = f >= HOWL && f <= HIT ? 0.035 * (f % 2 ? 1 : -1) : 0;
    bend(f, 2, 0.12 * breath - 0.14 * up);
    bend(f, 3, 0.35 * breath - (0.75 + shake) * up);
  }
  return join(M, hang(M, o, M.clips[0]), guard, 5, 7, true);
}

// Walking and running. With the step of Patamon made as small as she is, she was left behind, off the screen, where the game puts the
// partner back next to him: she covers the ground that he does. As he does, she goes forward while she is in the air; on the ground
// the paws stay where they landed, and the body only moves as much as they push it. Tired (3), he crawls and drags the paws: the body
// moves as his, and she lifts each paw to take it forward.
const PAWS = [...FRONT, ...HIND], NEAR = -10, SLOW = 16, LIFT = 16;       // NEAR: height of a paw that touches the ground; SLOW: more than this in a frame, crawling, is a step
function stride(M, c, his, crawl, rest) {
  const T = c.N - 1, D = his.l[c.N][0][2], o = { ...c, bytes: undefined, r: c.r.map((f) => f.map((x) => x.slice())), l: c.l.map((f) => f.map((x) => x.slice())) };
  const paw = Array.from({ length: T }, (_, f) => { const W = A.world(M, c.r[f + 1], c.l[f + 1]); return PAWS.map((L) => { const w = W[L[2]]; return { t: w.t, y: Math.max(...M.V[L[2]].map((p) => A.ap(w.M, p)[1])) + w.t[1] }; }); });
  const at = (f) => paw[(f % T + T) % T], down = (f, g) => at(f)[g].y > NEAR;
  // how far the body goes in each frame
  let go = Array.from({ length: T }, (_, f) => his.l[f + 2][0][2] - his.l[f + 1][0][2]);
  if (!crawl) {
    const push = go.map((_, f) => { const on = PAWS.map((_, g) => g).filter((g) => down(f, g) && down(f + 1, g)); return on.length ? Math.min(0, -on.reduce((s, g) => s + at(f + 1)[g].t[2] - at(f)[g].t[2], 0) / on.length) : null; });
    const left = D - push.reduce((s, x) => s + (x || 0), 0), air = push.filter((x) => x === null).length;
    go = push.map((x) => x === null ? left / air : x);
  }
  const root = [0];
  for (const x of go) root.push(root[root.length - 1] + x);
  const z = (f, g) => at(f)[g].t[2] + root[(f % T + T) % T] + D * Math.floor(f / T);
  // each paw stays in the middle of the places it goes through while it touches the ground, flat on it as when she stands, and reaches
  // that place in the two frames around
  const stand = A.world(M, rest.r[1], rest.l[1]), mix = (a, b, k) => { const p = A.quat(A.angles(a, [0, 0, 0], 1e-6)); let q = A.quat(A.angles(b, [0, 0, 0], 1e-6)); if (p.reduce((s, x, i) => s + x * q[i], 0) < 0) q = q.map((x) => -x); const m = p.map((x, i) => x + (q[i] - x) * k), n = Math.hypot(...m); return A.qm(m.map((x) => x / n)); };
  PAWS.forEach((L, g) => {
    const hold = (f) => down(f, g) && down(f + 1, g) && (!crawl || Math.abs(z(f + 1, g) - z(f, g)) < SLOW), fix = Array(T).fill(null);
    for (let f = 0; f < T; f++) {
      if (!hold(f) || hold(f - 1)) continue;
      let e = f;
      while (hold(e) && e < f + T) e++;
      let mid = 0;
      for (let q = f; q <= e; q++) mid += z(q, g) / (e - f + 1);
      for (let q = f; q <= e; q++) fix[q % T] = mid - z(q, g);
    }
    const is = (f) => fix[(f % T + T) % T] !== null, lift = (f) => { let a = 1, b = 1; while (a < T && !is(f - a)) a++; while (b < T && !is(f + b)) b++; return LIFT * Math.sin(Math.PI * a / (a + b)); };
    for (let f = 0; f < T; f++) {
      const up = crawl && !is(f) ? Math.max(0, lift(f) + Math.min(0, at(f)[g].y)) : 0;
      let d = fix[f], flat = 1;
      if (d === null) {
        const near = [[1, 2 / 3], [2, 1 / 3]].flatMap(([q, k]) => [f - q, f + q].map((h) => [fix[(h % T + T) % T], k])).filter(([x]) => x !== null);
        [d, flat] = near.length ? [near[0][0] * near[0][1], near[0][1]] : [0, 0];
      }
      if (!flat && up < 0.5) continue;
      const w = A.world(M, o.r[f + 1], o.l[f + 1])[L[2]], R = mix(w.M, stand[L[2]].M, flat), y = w.t[1] + (stand[L[2]].t[1] - w.t[1]) * (is(f) ? 1 : 0);
      ik(M, o, f + 1, L, [w.t[0], y - up, w.t[2] + d], R);
    }
    for (const b of L) o.r[c.N][b] = o.r[1][b].slice();
  });
  root.forEach((x, f) => { o.l[f + 1][0][2] = Math.round(x); });
  return o;
}

// The collar goes with the head, and when the head bends far back or down it opened on the other side of the neck: it follows only half.
function collar(c, rest) {
  const home = A.tr(A.rot(rest.r[1][3]));
  c.r = c.r.map((r) => r && r.map((x, b) => {
    if (b !== 8) return x;
    const q = A.quat(A.angles(A.mul(home, A.rot(r[3])), [0, 0, 0], 1e-6)), s = q[3] < 0 ? -1 : 1, a = 2 * Math.acos(Math.min(1, Math.abs(q[3])));
    return A.angles(turn(q.slice(0, 3).map((v) => -s * v), a * 0.5), [0, 0, 0], 1e-6);
  }));
}

async function shape({ dcb, dw1 }) {
  const raw = reorder(await dcb.list.find((x) => x.num === 145).load(), ORDER), m = joints(raw, JOINTS, { split: [7] });
  const r = convert(m, {
    0: { frames: cut(m, 0, 41, [[1, 0], [41, 60]]), loop: [1, 41] },
    40: { frames: cut(m, 4, 40, [[1, 0], [40, 58]]) },
    42: { frames: cut(m, 6, 72, [[1, 0], [60, 92], [72, 110]]) },
    43: { frames: cut(m, 5, 60, [[1, 0], [60, 108]]) },
    46: { frames: cut(m, 1, 18, [[1, 60], [4, 78], [7, 98], [10, 100], [18, 100]]), move: steps(18, [[1, 0], [4, 0], [7, -70], [10, -70], [16, 0], [18, 0]]) },
    53: { frames: cut(m, 6, 58, [[1, 66], [10, 96], [58, 96]]) }
  }, { moves: 8, spare: { tri: m.tris.indexOf(raw.tris[EYE_TRIANGLE]), copies: 4, size: EYE.slice(2) } });
  const [gm, gs] = await dw1.list.find((x) => x.num === PATAMON).raw(), G = A.load(gm, gs), M = A.load(r.mmd, r.sk), out = {}, rest = M.clips[0];
  for (const k in G.clips) if (!OWN.includes(+k)) out[k] = hang(M, ground(M, A.transfer(M, G, MAP, G.clips[k], SIZE), G, G.clips[k], []), rest);
  for (const k of [2, 3, 4, 35, 36]) out[k] = stride(M, out[k], G.clips[k], k === 3, rest);
  const guard = { r: out[33].r[1], l: out[33].l[1] };
  // the sounds of Patamon, and his eyes, at the same moment of each animation
  const like = (k, N) => (t) => ({ ...t, f: Math.max(1, Math.round(A.place(G.clips[k].N, N, t.f))) });
  for (const k of OWN) out[k] = { ...M.clips[k], bytes: undefined, sounds: G.clips[k].sounds.map(like(k, M.clips[k].N)) };
  const far = G.clips[40], gone = out[40];      // thrown back as far as he is
  gone.l.forEach((l, f) => { const x = 1 + (f - 1) * (far.N - 1) / (gone.N - 1), i = Math.floor(x), j = Math.min(far.N, i + 1); l[0] = far.l[i][0].map((v, q) => Math.round((v + (far.l[j][0][q] - v) * (x - i)) * SIZE)); });
  out[40] = join(M, gone, guard, 2, 5, false);
  out[42] = join(M, out[42], guard, 3, 8, false);
  out[43] = join(M, out[43], guard, 3, 0, false);
  out[44] = join(M, out[44], { r: out[43].r[out[43].N], l: out[43].l[out[43].N] }, 7, 0, false);
  out[46] = { ...join(M, out[46], guard, 2, 6, false), sounds: [{ f: 5, s: 0x437 }] };
  out[53] = { ...howl(M, out[53], guard), sounds: [{ f: HOWL - 1, s: 0x437 }] };
  // Her voice is the one of Koromon: in the everyday movements and the victory she cries when he does, with the same sounds (3xx: outside
  // battles). Steps and the like (1xx) stay the ones of the movement.
  const [km, ks] = await dw1.list.find((x) => x.num === KOROMON).raw(), K = A.load(km, ks);
  for (const k in out) {
    if (+k > 42 || !K.clips[k]) continue;
    const cries = K.clips[k].sounds.filter((x) => x.s >> 8 === 3).map((x) => ({ ...x, f: Math.max(1, Math.round(A.place(K.clips[k].N, out[k].N, x.f))) }));
    out[k].sounds = [...out[k].sounds.filter((x) => x.s >> 8 < 3), ...cries].sort((a, b) => a.f - b.f);
  }
  for (const c of Object.values(out)) collar(c, rest);
  // the game only adds up the movements: what the last frame of a loop lacks to be the first one again piles up at every turn
  for (const c of Object.values(out)) for (const p of c.loops) if (p.e <= c.N) for (let b = 1; b < M.n; b++) { c.r[p.e][b] = c.r[p.s][b].slice(); c.l[p.e][b] = c.l[p.s][b].slice(); }
  const looks = { clips: Object.fromEntries(Object.keys(out).map((k) => [k, { tex: G.clips[k].tex.filter((t) => t.b[0] === 0).map(like(k, out[k].N)) }])) };
  looks.clips[53].tex = [[1, 44], [9, 28], [HIT + 4, 44]].map(([f, x]) => ({ f, b: [0, x] }));
  eyes(r, out, looks, { from: Object.keys(out).map((k) => [k, k]), kind: LIDS, box: EYE, inside: [0, 7, 8, 9, 10, 11, 12, 13, 14], line: 9, skin: 4, shade: 6, half: (t) => 7 - 1.5 * t, shut: (t) => 10 + 4 * Math.sin(Math.PI * t), smile: (t) => 13 - 5 * Math.sin(Math.PI * t) });
  const swap = mouths(r.tim, MOUTH);
  for (const k in out) {
    const his = G.clips[k].tex.filter((t) => t.b[0] === 40).map(like(k, out[k].N)).map((t) => [t.f, HIS[t.b[1]]]);
    const mine = TALK[k] || his.map(([f, m]) => [f, m === WIDE && PANT.includes(+k) ? SMALL : m === SMILE && UPSET.includes(+k) ? SAD : m]);
    out[k].tex = [...out[k].tex, ...mine.filter((x, i) => !i || x[1] !== mine[i - 1][1]).map(([f, m]) => swap(f, m))].sort((a, b) => a.f - b.f);
  }
  return { M, r, out };
}

// discs: { dw1: {disc, list}, dcb: {list} }. Returns { file name: bytes }. The voice is the one of Koromon: in battle by `voice`
// in digimon.txt, outside by a file, as his is the set 0 of the disc, which the game takes for none in the species that are not its partners.
export async function build(discs, step) {
  const { M, r, out } = await shape(discs);
  step(0.7);
  return { "SALAMON.MMD": A.save(M, out), "SALAMON.TIM": picture(r.tim, bytes(FIGURES), bytes(PALETTE)), "SALAMON_skeleton.bin": r.sk, "SALAMON_daily.VHB": await voice(discs.dw1.disc), "icon.tim": bytes(ICON), "digimon.txt": Uint8Array.from(TEXT, (c) => c.charCodeAt(0)) };
}
