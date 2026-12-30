// Garudamon: model, posture, attacks and the fall after a hit from Digimon World 2; defeat from Digital Card Battle, whose model
// has the same parts. The rest are the movements of Leomon over a standing posture of hers, with the wings of the posture of battle.
import { convert, sample } from "../lib/own.js";
import * as A from "../lib/anim.js";
import { qmul } from "../lib/psx.js";
import { cut, steps, fitter } from "../lib/borrow.js";
import { eyes } from "../lib/eyes.js";
import { FIGURES, PALETTE, ICON, TEXT } from "./garudamon_assets.js";

// bones: 1 hips, 2 chest, 3 head, 4-8 beak, crest and feathers, 9-11 and 12-14 arms, 15-18 and 20, 25-27 legs, 19 tail,
// 21-22 and 23-24 wings, the places where the effect of the finisher looks for them (finishers.c). ORDER, CARDS: the same bones
// in the two models they come from
const ORDER = [17, 0, 3, 4, 5, 6, 7, 8, 9, 10, 11, 14, 15, 16, 18, 19, 20, 21, 22, 23, 12, 13, 1, 2, 24, 25, 26];
const CARDS = [13, 0, 1, 23, 24, 2, 25, 26, 10, 11, 12, 7, 8, 9, 14, 15, 16, 17, 22, 18, 5, 6, 3, 4, 19, 20, 21];
const SAME = ORDER.map((_, i) => i === 3 || i === 4 ? 0 : i + 1);       // these two are not the same part
const MAP = [11, 2, 3, 0, 0, 0, 0, 0, 8, 9, 10, 5, 6, 7, 15, 16, 17, 18, 12, 19, -2, -2, -2, -2, 20, 21, 22];       // of Leomon
const SCALE = 0.235, SIZE = 1.03;       // SIZE: compared to Leomon
const TAIL_BONES = [19], HEAD_BONES = [3, 4, 5, 6, 7, 8], ARM_BONES = [[9, 10, 11], [12, 13, 14]], LEG_BONES = [[15, 16, 17], [20, 25, 26]], WING_BONES = [21, 22, 23, 24], WINGS = [[21, 22], [23, 24]];
const { ground, clear, hands, join } = fitter({ map: MAP, size: SIZE, tail: TAIL_BONES, head: HEAD_BONES, arms: ARM_BONES, legs: LEG_BONES, hisLoose: [3, 4, 13, 14] });
const LEOMON = 48, STANDING = 20;       // STANDING: frame of the second attack where she stands straight
// attacks that come from Leomon: [number here, number in Leomon]
const FROM_LEOMON = [[47, 48], [50, 47], [51, 50], [54, 54], [55, 55]];
// The effect of a technique has its own clock and does not look at the animation. RELEASE: frame on which it leaves, for each
// attack made here (read from the scripts of the disc; 56 from finishers.c). The blow has to be on that frame.
const RELEASE = { 46: 12, 47: 12, 48: 28, 49: 22, 52: 22, 53: 29, 56: 40 };
const EYE = [4, 3, 20, 14], EYE_TRIANGLE = 96;       // place of the eye in its piece of texture; x and width in multiples of 4

// The hips become the first bone and carry the chest (in Digimon World 2 they are two separate skeletons).
function rebuild(m, order) {
  const to = [], n = order.length, conj = (q) => [-q[0], -q[1], -q[2], q[3]];
  order.forEach((o, i) => { to[o] = i; });
  const turn = (q, v) => qmul(qmul(q, [...v, 0]), conj(q)).slice(0, 3), hips = order[0], chest = order[1], apart = m.bones[chest].parent < 0;
  const clips = m.clips.map((c) => {
    const trs = new Float32Array(c.trs.length);
    for (let f = 0; f < c.n; f++) order.forEach((o, i) => {
      const x = [...c.trs.subarray((f * n + o) * 10, (f * n + o) * 10 + 10)];
      if (o === chest && apart) {
        const h = c.trs.subarray((f * n + hips) * 10, (f * n + hips) * 10 + 7), q = conj([...h.subarray(3, 7)]);
        const t = turn(q, [0, 1, 2].map((k) => x[k] - h[k])), r = qmul(q, x.slice(3, 7));
        x.splice(0, 7, ...t, ...r);
      }
      trs.set(x, (f * n + i) * 10);
    });
    return { ...c, trs };
  });
  const bones = order.map((o, i) => ({ parent: i === 1 ? 0 : m.bones[o].parent < 0 ? -1 : to[m.bones[o].parent] }));
  return { ...m, clips, bones, mats: m.mats, vram: m.vram, tris: m.tris.map((t) => ({ ...t, b: to[t.b] })) };
}
const index = (m, id) => m.clips.findIndex((c) => c.id === id);
// `cut` with the first and the last frame of the original; the body goes where it goes in the original only up and down
const part = (m, id, N, a, b) => cut(m, index(m, id), N, [[1, a], [N, b]]);

// `F` higher in the air: [frame, height], in the units of the model here
const lift = (F, keys) => F.map((r, i) => {
  let k = 0;
  while (k < keys.length - 2 && i + 1 > keys[k + 1][0]) k++;
  const [a, x] = keys[k], [b, y] = keys[k + 1], t = Math.max(0, Math.min(1, (i + 1 - a) / (b - a)));
  r[0][0][1] -= (x + (y - x) * t * t * (3 - 2 * t)) / SCALE;
  return r;
});
// frames that go through poses of several animations: [frame here, animation, frame in the original]
function poses(m, keys) {
  const at = (id, x) => sample(m, m.clips[index(m, id)], x), F = [];
  for (let f = 1, i = 0; f <= keys.at(-1)[0]; f++) {
    while (i < keys.length - 2 && f > keys[i + 1][0]) i++;
    const [a, p, x] = keys[i], [b, q, y] = keys[i + 1], k = (f - a) / (b - a);
    let r;
    if (p === q) r = at(p, x + (y - x) * k);
    else {
      const A = at(p, x), B = at(q, y);
      r = A.map(([t, u], n) => {
        const [t2, u2] = B[n], s = u.reduce((z, v, j) => z + v * u2[j], 0) < 0 ? -1 : 1, w = u.map((v, j) => v + (s * u2[j] - v) * k), l = Math.hypot(...w);
        return [t.map((v, j) => v + (t2[j] - v) * k), w.map((v) => v / l)];
      });
    }
    r[0][0][0] = r[0][0][2] = 0;
    F.push(r);
  }
  return F;
}
// The two halves of a wing touch along an edge. In the attacks the outer one also turns across that edge and the wing opens in the
// middle; here it only turns around it, as a hinge.
function hinges(M, rest) {
  const ap = (m, v) => [0, 3, 6].map((i) => m[i] * v[0] + m[i + 1] * v[1] + m[i + 2] * v[2]), sub = (a, b) => a.map((x, i) => x - b[i]), mid = (a, b) => a.map((x, i) => (x + b[i]) / 2);
  const unit = (a) => { const l = Math.hypot(...a); return a.map((x) => x / l); }, cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
  const edges = WINGS.map(([a, b]) => {
    const Q = A.rot(rest.r[b]), near = [];
    for (const v of M.V[b]) { const q = ap(Q, v).map((x, i) => x + rest.l[b][i]); for (const p of M.V[a]) near.push([Math.hypot(...sub(p, q)), p, v]); }
    near.sort((x, y) => x[0] - y[0]);
    const one = near[0], two = near.find((x) => x[1] !== one[1] && x[2] !== one[2]);
    return { b, axis: unit(sub(two[1], one[1])), mine: sub(two[2], one[2]), here: mid(one[1], two[1]), there: mid(one[2], two[2]) };
  });
  return (c) => {
    c.bytes = undefined;
    for (const e of edges) for (let f = 1; f <= c.N; f++) {
      const Q = A.rot(c.r[f][e.b]), u = unit(ap(Q, e.mine)), w = cross(u, e.axis), k = 1 + u.reduce((s, x, i) => s + x * e.axis[i], 0), l = Math.hypot(...w, k);
      const T = A.mul(A.qm(k > 1e-6 ? [...w, k].map((x) => x / l) : [0, 0, 0, 1]), Q), t = ap(T, e.there);
      c.r[f][e.b] = A.angles(T, f > 1 ? c.r[f - 1][e.b] : c.r[f][e.b], 1e-6);
      c.l[f][e.b] = e.here.map((x, i) => Math.round(x - t[i] + 1e-6));
    }
    return c;
  };
}

async function shape({ dw2, dcb, dw1 }) {
  const [two, cards] = await Promise.all([dw2.list.find((x) => x.num === 187).load(), dcb.list.find((x) => x.num === 138).load()]);
  const m = rebuild(two, ORDER), k = rebuild(cards, CARDS);
  const idle = [...part(m, 0, 27, 0, 39), ...part(m, 0, 1, 0, 0)];
  const r = convert(m, {
    0: { frames: idle, loop: [1, idle.length] },
    1: { frames: part(m, 60, 2, STANDING, STANDING) },
    // hit, thrown back, on the ground, getting up
    40: { frames: poses(m, [[1, 10, 0], [3, 10, 3], [6, 21, 3], [10, 22, 6], [14, 22, 20], [17, 90, 0], [26, 90, 9], [32, 90, 16], [42, 90, 30]]) },
    46: { frames: cut(m, index(m, 50), 28, [[1, 0], [4, 14], [7, 40], [RELEASE[46] - 2, 52], [18, 60], [28, 65]]), sounds: [[2, 0x436], [RELEASE[46] - 1, 0x437]] },
    48: { frames: cut(m, index(m, 70), 46, [[1, 0], [10, 14], [24, 38], [RELEASE[48], 45], [34, 52], [46, 64]]), sounds: [[4, 0x436], [RELEASE[48] - 1, 0x437]] },
    49: { frames: cut(m, index(m, 80), 40, [[1, 0], [9, 18], [18, 41], [RELEASE[49], 49], [28, 55], [40, 64]]), sounds: [[4, 0x436], [RELEASE[49] - 1, 0x437]], move: steps(40, [[1, 0], [12, 0], [RELEASE[49], -170], [40, -170]]) },
    52: { frames: cut(m, index(m, 60), 38, [[1, 0], [9, 24], [18, 43], [RELEASE[52], 50], [28, 57], [38, 70]]), sounds: [[4, 0x436], [RELEASE[52] - 1, 0x437]], move: steps(38, [[1, 0], [17, 0], [RELEASE[52], -90], [28, -90], [38, 0]]) },
    // folds in her wings, opens them and throws the head forward: the beam comes out of the beak and she holds the posture
    53: { frames: cut(m, index(m, 50), 50, [[1, 0], [11, 17], [24, 39], [RELEASE[53], 50], [42, 60], [50, 65]]), sounds: [[4, 0x436], [RELEASE[53] - 1, 0x437]] },
    // she takes off, gathers the shadow in the wings up there and opens them
    56: { frames: lift(cut(m, index(m, 80), 62, [[1, 0], [8, 18], [14, 28], [19, 34], [26, 41], [36, 46], [RELEASE[56], 52], [50, 60], [62, 66]]), [[13, 0], [30, 190], [50, 190], [60, 0]]), sounds: [[4, 0x436], [RELEASE[56] - 1, 0x437]] }
  }, { scale: SCALE, moves: 11, spare: { tri: EYE_TRIANGLE, copies: 3, size: EYE.slice(2) } });
  const whole = (id, N) => ({ frames: part(k, id, N, 0, k.clips[index(k, id)].n - 1) });
  const rk = convert(k, { 0: { frames: part(k, 0, 2, 0, 0) }, 43: whole(5, 60) }, { scale: 1 });
  const [gm, gs] = await dw1.list.find((x) => x.num === LEOMON).raw(), G = A.load(gm, gs), K = A.load(rk.mmd, rk.sk), M = A.load(r.mmd, r.sk), out = {};
  M.legs = LEG_BONES;
  const own = M.clips, battle = own[0], up = own[1], guard = { r: battle.r[1], l: battle.l[1] };
  // defeat: from the posture of battle there to the posture of battle here
  const share = (A.low(M, A.world(M, battle.r[1], battle.l[1])) - battle.l[1][1][1]) / (A.low(K, A.world(K, K.clips[0].r[1], K.clips[0].l[1])) - K.clips[0].l[1][1][1]);
  const hers = (c) => A.transfer(M, K, SAME, c, share);
  // everyday movements, over the standing posture; the wings go on as in the posture of battle
  const wings = (c) => {
    for (let f = 1; f <= c.N; f++) for (const b of WING_BONES) { const g = 1 + (c.N > 1 ? Math.round((f - 1) * (battle.N - 1) / (c.N - 1)) % (battle.N - 1) : 0); c.r[f][b] = battle.r[g][b].slice(); c.l[f][b] = battle.l[g][b].slice(); }
    return c;
  };
  const bring = (c) => {
    M.clips = { ...own, 0: { ...up, bytes: undefined } };
    const o = wings(A.transfer(M, G, MAP, c, SIZE));
    M.clips = own;
    return clear(M, hands(M, ground(M, o, G, c, [])), 19, TAIL_BONES, 1.4);
  };
  for (const q in G.clips) if (q < 46) out[q] = bring(G.clips[q]);
  for (const [to, from] of FROM_LEOMON) out[to] = bring(G.clips[from]);
  for (const q of [0, 33]) out[q] = { ...battle, bytes: undefined, sounds: out[q].sounds };
  // the game only adds up the movements: what the last frame of a loop lacks to be the first one again piles up at every turn
  for (const c of Object.values(out)) for (const p of c.loops) if (p.e <= c.N) for (let b = 1; b < M.n; b++) { c.r[p.e][b] = c.r[p.s][b].slice(); c.l[p.e][b] = c.l[p.s][b].slice(); }
  // hit from the front she falls on her back, from behind on her front. She ends as far away as Leomon,
  // but goes all the way before lying still: he comes back a little while he gets up, which she would do sliding
  const far = G.clips[40], gone = own[40], DOWN = 14;
  gone.l.forEach((l, f) => { const k = 1 - Math.max(0, Math.min(1, (f - 2) / (DOWN - 2))); l[0] = far.l[far.N][0].map((x, i) => Math.round((far.l[1][0][i] + (x - far.l[1][0][i]) * (1 - k * k)) * SIZE + 1e-6)); });
  out[40] = { ...join(M, gone, guard, 2, 5, false), sounds: far.sounds };
  out[41] = join(M, out[41], guard, 2, 5, false);
  out[43] = { ...join(M, hers(K.clips[43]), guard, 3, 0, false), sounds: G.clips[43].sounds };
  out[44] = join(M, join(M, out[44], { r: out[43].r[out[43].N], l: out[43].l[out[43].N] }, 5, 0, false), guard, 0, 5, false);
  for (const q of [46, 48, 49, 52, 53, 56]) out[q] = join(M, own[q], guard, 3, 7, false);
  const hinge = hinges(M, guard);
  for (const q in out) hinge(out[q]);
  eyes(r, out, G, { from: FROM_LEOMON, kind: { 12: 1, 18: 2 }, box: EYE, inside: [7, 8, 10, 11, 12], line: 7, skin: 3, shade: 4, half: (t) => 7 - 2.5 * t, shut: (t) => 9 - 2.5 * t });
  return { M, G, r, out };
}

// discs: { dw1, dw2, dcb: {disc, list} }. Returns { file name: bytes }. The voice is the one of Birdramon (`voice` in digimon.txt).
export async function build(discs, step) {
  const { M, r, out } = await shape(discs), T = r.tim;
  step(0.7);
  const hex = (h) => Uint8Array.from(h.match(/../g), (x) => parseInt(x, 16)), px = hex(FIGURES);
  for (let y = 0; y < 32; y++) T.set(px.subarray(y * 16, y * 16 + 16), 544 + (96 + y) * 128 + 112);
  T.set(hex(PALETTE), 500);
  return { "GARUDAMON.MMD": A.save(M, out), "GARUDAMON.TIM": T, "GARUDAMON_skeleton.bin": r.sk, "icon.tim": hex(ICON), "digimon.txt": Uint8Array.from(TEXT, (c) => c.charCodeAt(0)) };
}
