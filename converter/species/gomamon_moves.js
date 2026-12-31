// Movements of Gomamon written by hand, for a body that lies on its belly: poses at some frames, between which each number goes smoothly.
// Lengths in units of the model, angles in degrees; forward is -z and up is -y. For the paws the first number points out of the body.
//   r c h   how the hips turn, the chest seen from them and the head seen from the chest: forward, to the side, sideways
//   d n     how far the chest and the head slide from their joints        air   how high the body is above the ground
//   w       0: the paw stays where it stands, flat on the ground; 1: it follows the chest, with the arm to `u`, the claws to `g`, the palm to `p`
//   s       where the paw stands, from its place, going up with the body      t   the tail: up, to the side
//   a       how far the shoulder slides from its place
//   v       how much the hind flippers follow the hips instead of lying flat        e   how much the ears fold against the head
import * as A from "../lib/anim.js";
import { align, basis, track } from "../lib/puppet.js";
import { slerp } from "../lib/borrow.js";

const D = Math.PI / 180, add = (a, b) => a.map((x, i) => x + b[i]), sub = (a, b) => a.map((x, i) => x - b[i]), len = (a) => Math.hypot(...a);
const X = (a) => [1, 0, 0, 0, Math.cos(a), -Math.sin(a), 0, Math.sin(a), Math.cos(a)], Y = (a) => [Math.cos(a), 0, Math.sin(a), 0, 1, 0, -Math.sin(a), 0, Math.cos(a)], Z = (a) => [Math.cos(a), -Math.sin(a), 0, Math.sin(a), Math.cos(a), 0, 0, 0, 1];
const turn = ([x, y, z]) => A.mul(Y(y * D), A.mul(X(x * D), Z(z * D)));
const HIPS = 1, CHEST = 2, HEAD = 3, ARMS = [[14, 15], [16, 17]], FLIPPERS = [18, 19], TAIL = [20, 21], LOOSE = [4, 5, 6, 7, 8, 9, 10, 11, 12, 13], EARS = [6, 10];
const FREE = { u: [0.3, 0.9, -0.35], g: [0.5, 0.2, -0.85], p: [0, 1, 0] };       // the arm when nothing else is said

export function poser(M, rest, idle) {
  const W0 = A.world(M, rest.r, rest.l), side = ARMS.map(([a]) => Math.sign(W0[a].t[0])), out = (s, v) => [v[0] * s, v[1], v[2]];
  const low = (W, bones) => Math.max(...bones.flatMap((b) => M.V[b].map((p) => A.ap(W[b].M, p)[1] + W[b].t[1]))), floor = low(W0, [HIPS]);
  const paw = ARMS.map(([, b]) => { const m = M.V[b].reduce((s, p) => add(s, p), [0, 0, 0]).map((x) => x / M.V[b].length), q = A.ap(W0[b].M, m); return basis([q[0], 0, q[2]], [0, 1, 0]); });
  const home = { r: [0, 0, 0], c: [0, 0, 0], h: [0, 0, 0], d: [0, 0, 0], n: [0, 0, 0], air: [0], t: [0, 0], v: [0], e: [0] };
  for (const n of "LR") Object.assign(home, { [n + "w"]: [0], [n + "s"]: [0, 0, 0], [n + "a"]: [0, 0, 0], ...Object.fromEntries(Object.entries(FREE).map(([k, v]) => [n + k, v])) });

  // `keys`: { frame: { channel: value } }, "rest" for a whole pose or for a value; `floor`: the bones of the body that touch the ground
  return function act({ N, loops = [], sounds = [], go = null, on = [HIPS, CHEST, HEAD] }, keys) {
    const t = {}, o = { N, loops, sounds, tex: [], r: [], l: [] }, whole = loops.find((p) => p.s === 1 && p.e === N), T0 = idle.N - 1;
    for (const f of Object.keys(keys).map(Number).sort((a, b) => a - b)) for (const [k, v] of Object.entries(keys[f] === "rest" ? home : keys[f])) for (const n of k in home ? [k] : ["L" + k, "R" + k]) {
      const T = t[n] = t[n] || [];
      if (T.at(-1)?.[0] === f) T.pop();
      T.push([f, v === "rest" ? home[n] : [].concat(v)]);
    }
    for (let f = 1; f <= N; f++) {
      const v = (k) => t[k] ? track(t[k], f, whole && [1, N]) : home[k], R = o.r[f] = rest.r.map((x) => x.slice()), L = o.l[f] = rest.l.map((x) => x.slice()), W = [{ M: [1, 0, 0, 0, 1, 0, 0, 0, 1], t: [0, 0, 0] }];
      const set = (b, m) => { R[b] = A.angles(A.mul(A.tr(W[M.par[b]].M), m), f > 1 ? o.r[f - 1][b] : rest.r[b], 1e-6); put(b); };
      const put = (b) => { const P = W[M.par[b]]; W[b] = { M: A.mul(P.M, A.rot(R[b])), t: add(A.ap(P.M, L[b]), P.t) }; };
      const at = (b, p) => { const P = W[M.par[b]]; L[b] = A.ap(A.tr(P.M), sub(p, P.t)).map((x) => Math.round(x)); };       // puts the joint of a bone there
      const shift = (b, d) => { L[b] = add(L[b], A.ap(A.tr(W0[M.par[b]].M), d)).map((x) => Math.round(x)); };
      const hips = turn(v("r")), chest = A.mul(hips, turn(v("c"))), head = A.mul(chest, turn(v("h")));
      set(HIPS, A.mul(hips, W0[HIPS].M));
      shift(CHEST, v("d")); set(CHEST, A.mul(chest, W0[CHEST].M));
      shift(HEAD, v("n")); set(HEAD, A.mul(head, W0[HEAD].M));
      // the height comes from the body, never from a paw, an ear or the tail
      const up = Math.round(floor - low(W, on) - v("air")[0]);
      L[HIPS][1] += up; for (const b of [HIPS, CHEST, HEAD]) W[b].t[1] += up;
      const g = 1 + (f - 1) % T0;
      for (const b of LOOSE) R[b] = idle.r[whole && N - 1 !== T0 ? 1 : g][b].slice();
      for (const b of LOOSE) put(b);
      EARS.forEach((b, i) => { const k = v("e")[0]; if (k) set(b, A.mul(head, A.mul(Z(-side[i] * k * D), A.mul(A.tr(head), W[b].M)))); });
      ARMS.forEach(([a, b], i) => {
        const n = "LR"[i], s = side[i], w = Math.max(0, Math.min(1, v(n + "w")[0])), d0 = sub(W0[b].t, W0[a].t), size = len(d0), T = A.mul(chest, W0[a].M), was = A.ap(chest, d0);
        L[a] = add(L[a], A.ap(A.tr(W0[CHEST].M), out(s, v(n + "a")))).map((x) => Math.round(x));
        put(a);
        const pose = (lift) => {
          const S = W[a].t, aim = add(add(W0[b].t, out(s, v(n + "s"))), [0, -v("air")[0], 0]), to = sub(aim, S), stretch = Math.max(size * 0.8, Math.min(size * 1.2, len(to))), dir = to.map((x) => x / len(to));
          const raise = (d) => { const q = sub(d, [0, lift, 0]); return q.map((x) => x / len(q)); }, u = raise(A.ap(chest, out(s, v(n + "u")))), stand = A.angles(A.mul(align(was, dir), T), [0, 0, 0], 1e-6), free = A.angles(A.mul(align(was, u), T), [0, 0, 0], 1e-6);
          set(a, A.rot(slerp(stand, free, w, [0, 0, 0])));
          const flat = W0[b].M, loose = A.mul(basis(raise(A.ap(chest, out(s, v(n + "g")))), A.ap(chest, out(s, v(n + "p")))), A.mul(A.tr(paw[i]), W0[b].M));
          const long = stretch + (size - stretch) * w, along = A.ap(W[a].M, A.ap(A.tr(W0[a].M), d0));
          at(b, add(S, along.map((x) => x * long / size)));
          set(b, A.rot(slerp(A.angles(flat, [0, 0, 0], 1e-6), A.angles(loose, [0, 0, 0], 1e-6), w, [0, 0, 0])));
        };
        pose(0);
        for (let k = 0.1; w && k < 3 && low(W, [a, b]) > floor + 3; k += 0.1) pose(k);       // a paw that follows the chest does not go into the ground either
      });
      FLIPPERS.forEach((b) => {       // lying flat, or pointing back
        const k = v("v")[0], flat = A.angles(W0[b].M, [0, 0, 0], 1e-6), own = A.angles(A.mul(A.mul(hips, Y(-Math.sign(W0[b].t[0]) * 62 * D)), W0[b].M), [0, 0, 0], 1e-6);
        set(b, A.rot(slerp(flat, own, k, [0, 0, 0])));
        const y = low(W, [b]) - floor; if (k < 1 && (y > 0 || !v("air")[0])) { at(b, add(W[b].t, [0, -y * (1 - k), 0])); put(b); }
      });
      // the tail stays level when the hips lean forward or back, and goes with them when they roll
      const [ups, to] = v("t"), [pitch] = v("r");
      TAIL.forEach((b, i) => { R[b] = idle.r[whole && N - 1 !== T0 ? 1 : g][b].slice(); put(b); set(b, A.mul(hips, A.mul(turn([-pitch * (1 - v("v")[0]) - ups * (1 + i * 0.5), to * (1 + i * 0.5), 0]), A.mul(A.tr(hips), W[b].M)))); });
      const y = low(W, TAIL) - floor; if (y > 0) L[TAIL[0]] = A.ap(A.tr(W[HIPS].M), sub(add(W[TAIL[0]].t, [0, -y, 0]), W[HIPS].t)).map((x) => Math.round(x));
      if (go) L[0] = [0, 0, Math.round(go(f))];
    }
    for (const p of loops) for (let b = 1; b < M.n; b++) { o.r[p.e][b] = o.r[p.s][b].slice(); o.l[p.e][b] = o.l[p.s][b].slice(); }
    return o;
  };
}

// lying on his back: the hips, the chest and the head on the ground, the mane under them
const BACK = { r: [-138, 0, 0], c: [-8, 0, 0], h: [52, 0, 0], n: [0, 20, 0], w: 1, v: 1, t: [0, 0], e: 0, u: [0.85, 0.1, -0.5], g: [0.9, 0.1, -0.4], p: [0, 1, 0], air: 0 };
const LOW = { d: [0, 9, 0], c: [30, 0, 0], h: [-16, 0, 0], n: [0, 34, -16] };       // the chin on the ground
const APART = { w: 1, u: [0.75, 0.4, -0.6], g: [0.45, -0.45, -0.75], p: [-0.8, 0, -0.6] }, CLAP = { u: [-0.32, 0.45, -0.85], g: [0.02, -0.4, -0.9], p: [-1, 0, 0] };
const SEAL = { r: [-14, 0, 0], c: [-26, 0, 0], h: [26, 0, 0], t: [8, 0] };
const once = (N, to) => ({ N, loops: [{ s: 9, e: 10, c: 255 }], ...to });       // goes to a pose, which stays, and comes back

export function moves(M, rest, idle, like, release) {
  const act = poser(M, rest, idle), o = {};
  // tired: one low heave in each step. The body only advances while it is off the ground
  const D3 = -288, go = (f) => D3 * Math.max(0, Math.min(1, (f - 4) / 9));
  o[3] = act({ N: 17, loops: [{ s: 1, e: 17, c: 255 }], sounds: like(3, 17), go }, {
    1: { d: [0, 7, 0], c: [9, 0, 0], h: [10, 0, 0], air: 0, s: [0, 0, 0], w: 0, t: [0, 0] }, 4: { c: [2, 0, 0], h: [8, 0, 0], d: [0, 3, 0], air: 0, s: [0, 0, 0], w: 0 }, 5: { air: 11 }, 6: { air: 17 },
    9: { c: [-7, 0, 0], h: [16, 0, 0], d: [0, 0, 0], air: 22, s: [0, 0, -14], t: [-6, 0] }, 12: { air: 11 }, 13: { c: [3, 0, 0], h: [12, 0, 0], d: [0, 4, 0], air: 0, s: [0, 0, 0] }
  });
  // the food comes from above: he lifts his chest and his head, takes it with his mouth open, and chews
  o[8] = act({ N: 53, sounds: like(8, 53) }, {
    1: "rest", 8: { r: [-6, 0, 0], c: [-14, 0, 0], h: [-12, 0, 0], t: [6, 0] }, 15: { r: [-6, 0, 0], c: [-15, 0, 0], h: [-15, 0, 0] }, 19: { r: [-7, 0, 0], c: [-18, 0, 0], h: [-4, 0, 0] }, 23: { r: [0, 0, 0], c: [3, 0, 0], h: [10, 0, 0], t: [0, 0] },
    28: { c: [0, 0, 0], h: [0, 0, 0] }, 32: { h: [7, 0, 3] }, 36: { h: [-1, 0, 0] }, 40: { h: [7, 0, -3] }, 44: { h: [-2, 0, 0] }, 48: { h: [4, 0, 0] }, 53: "rest"
  });
  // yawns with his head up and only then lies down: the voice goes with the open mouth, the other sound with the chin on the ground
  const yawn = { c: [-10, 0, 0], h: [-16, 0, 0], t: [6, 0] };
  o[9] = act({ N: 61, sounds: like(9, 61).map((s) => ({ ...s, f: s.s >> 8 === 3 ? 8 : 34 })) }, { 1: "rest", 8: yawn, 13: { ...yawn, h: [-20, 0, 0] }, 19: yawn, 23: { c: [-2, 0, 0], h: [0, 0, 0], t: [0, 0] }, 35: LOW, 48: { ...LOW, c: [28, 0, 0], h: [-14, 0, 0] }, 61: LOW });
  // needs the toilet: low, shivering with the tail up; then relieved
  const strain = { d: [0, 2, 0], c: [7, 0, 0], h: [8, 0, 0], n: [0, 4, 0], t: [-22, 0] }, shiver = {};
  for (let f = 11; f <= 31; f += 4) shiver[f] = { ...strain, h: [8 + f % 8 / 2, 0, f % 8 === 3 ? 4 : -4] };
  o[10] = act({ N: 51, sounds: like(10, 51) }, { 1: "rest", 8: strain, ...shiver, 34: strain, 38: { d: [0, 0, 0], c: [-10, 0, 0], h: [-10, 0, 0], n: [0, 0, 0], t: [-4, 0] }, 43: { c: [-9, 0, 0], h: [-8, 0, 0], t: [0, 0] }, 51: "rest" });
  // says yes with his head and his chest, his belly and his paws on the ground
  const yes = { d: [0, 2, 0], c: [7, 0, 0], h: [20, 0, 0], n: [0, 4, -4] }, up = { d: [0, 0, 0], c: [-7, 0, 0], h: [-12, 0, 0], n: [0, 0, 0] };
  o[22] = act({ N: 21, sounds: like(22, 21) }, { 1: "rest", 4: up, 8: yes, 12: up, 16: yes, 21: "rest" });
  // pushes with both paws on what is ahead, a heave in each half of the cycle
  const HEAVE = [0, 0, 0, 48, 96, 108, 120, 132];       // how far, as Patamon: what he pushes moves with him
  const push = { r: [-6, 0, 0], c: [-10, 0, 0], h: [4, 0, 0], w: 1, a: [0, 4, -12], u: [0.12, 0.1, -1], g: [0.05, -0.97, -0.2], p: [0, -0.2, 0.97], t: [0, 0] }, heave = { r: [0, 0, 0], c: [2, 0, 0], h: [6, 0, 0], u: [0.12, -0.1, -1], t: [-8, 0] };
  o[27] = act({ N: 17, loops: [{ s: 1, e: 17, c: 255 }], sounds: like(27, 17), go: (f) => -HEAVE[(f - 1) % 8] - 144 * Math.floor((f - 1) / 8) }, { 1: push, 5: heave, 9: push, 13: heave, 17: push });
  // the attacks: `release` is the frame on which the effect leaves. With the head: he draws back over his hips and throws the chest and
  // the head forward, the four paws where they are
  const BACK_UP = { r: [-10, 0, 0], c: [-20, 0, 0], h: [-12, 0, 0], t: [6, 0] }, SPIT = { r: [0, 0, 0], d: [0, 0, -8], c: [9, 0, 0], h: [2, 0, 0], n: [0, 2, -8], t: [-14, 0] }, sounds = (k) => [{ f: 4, s: 0x436 }, { f: release[k] - 1, s: 0x437 }];
  o[46] = act({ N: 40, sounds: sounds(46) }, { 1: "rest", 6: { c: [6, 0, 0], h: [6, 0, 0] }, 14: BACK_UP, 17: BACK_UP, 20: SPIT, 30: { ...SPIT, c: [7, 0, 0] }, 40: "rest" });
  o[49] = act({ N: 40, sounds: sounds(49) }, { 1: "rest", 6: { c: [4, 0, 0], h: [12, 0, 0] }, 12: BACK_UP, 16: { ...BACK_UP, h: [-14, 0, 7] }, 20: { ...BACK_UP, h: [-14, 0, -7] }, 23: SPIT, 32: { ...SPIT, c: [7, 0, 0] }, 40: "rest" });
  // with the paws: sitting on his hips he lifts them and throws them forward together, the claws ahead and the palms facing each other
  const LIFT = { ...SEAL, h: [16, 0, 0], w: 1, u: [0.6, -0.3, -0.75], g: [0.35, -0.9, -0.25], p: [0, -0.3, 0.95] }, THROW = { r: [-8, 0, 0], c: [-12, 0, 0], h: [14, 0, 0], u: [0.1, 0.1, -1], g: [-0.05, -0.1, -1], p: [-1, 0, 0.05], t: [-12, 0] };
  for (const k of [47, 48]) o[k] = act({ N: 40, sounds: sounds(k) }, { 1: "rest", 6: LIFT, [release[k] - 3]: LIFT, [release[k]]: THROW, 28: { ...THROW, c: [-14, 0, 0], w: 1 }, 36: { w: 0 }, 40: "rest" });
  // claps like a seal, sitting up
  const claps = [9, 13, 17, 21, 25], clap = { 1: "rest", 6: { ...SEAL, ...APART } };
  for (const f of claps) { clap[f] = { ...CLAP, h: [22, 0, 0] }; clap[f + 2] = { u: APART.u, g: APART.g, p: APART.p, h: [28, 0, f % 8 === 1 ? 7 : -7] }; }
  o[11] = act({ N: 33, sounds: like(11, 33) }, { ...clap, 27: { ...SEAL, ...APART }, 33: "rest" });
  // draws back with his paws off the ground, the hips and the tail always on it, and shakes
  o[12] = act({ N: 31, sounds: like(12, 31) }, {
    1: "rest", 4: { r: [-12, 0, 0], c: [-22, 0, 0], h: [12, 0, 0], w: 1, u: [0.8, 0.1, -0.6], g: [0.7, -0.55, -0.45], p: [0, 0, -1], t: [14, 0] }, 9: { c: [-16, 0, 0], h: [8, 0, 0], w: 1 }, 13: { r: [-4, 0, 0], c: [-2, 0, 0], h: [6, 0, 0], w: 0, t: [6, 0] },
    17: { h: [4, 14, 0] }, 20: { h: [4, -14, 0] }, 23: { h: [4, 14, 0] }, 26: { h: [4, -10, 0] }, 31: "rest"
  });
  o[19] = act(once(17, { sounds: like(19, 17) }), { 1: "rest", 9: { d: [0, 9, 0], c: [12, 0, 0], h: [16, 24, 0], n: [0, 8, -4], t: [0, 14] }, 10: { d: [0, 9, 0], c: [12, 0, 0], h: [16, 24, 0], n: [0, 8, -4], t: [0, 14] }, 17: "rest" });
  o[24] = act(once(17, { sounds: like(24, 17) }), { 1: "rest", 9: { c: [-13, 0, 0], h: [-26, 0, 0] }, 10: { c: [-13, 0, 0], h: [-26, 0, 0] }, 17: "rest" });
  o[25] = act(once(17, { sounds: like(25, 17) }), { 1: "rest", 9: { d: [0, 6, 0], c: [10, 0, 0], h: [24, 0, 0], n: [0, 4, -4] }, 10: { d: [0, 6, 0], c: [10, 0, 0], h: [24, 0, 0], n: [0, 4, -4] }, 17: "rest" });
  // half up, turned to put a shoulder ahead: one paw across his face without touching it, the other holding him, the ears folded; all of it from the first frame
  const hide = { r: [-12, -16, 0], c: [-16, -8, 0], h: [44, 16, -8], n: [0, -22, 12], e: 30, Lw: 1, La: [0, 18, -14], u: [-0.15, 0.3, -0.95], g: [-0.6, -0.75, -0.25], p: [0, -0.3, 0.95] };
  o[37] = act({ N: 9, sounds: like(37, 9) }, { 1: hide, 4: { c: [-19, -8, 0] }, 9: hide });
  // struck: thrown on his back. Beaten: he sways, falls on his back and stays there. Getting up from there is in gomamon.js
  const hit = { r: [-14, 0, 0], c: [-14, 0, 0], h: [-10, 0, 0], w: 1, t: [6, 0], v: 0 };
  o[40] = act({ N: 19, sounds: like(40, 43).filter((s) => s.f <= 19) }, { 1: "rest", 3: { ...hit, air: 14 }, 5: { r: [-80, 0, 0], c: [-6, 0, 0], h: [20, 0, 0], v: 0.6, air: 16 }, 8: BACK, 10: { air: 5, h: [46, 0, 0] }, 12: BACK, 19: BACK });
  o[43] = act({ N: 30, sounds: like(43, 30) }, {
    1: "rest", 3: { r: [-6, 0, 0], c: [-14, 0, 0], h: [-16, 0, 0], w: 0 }, 9: { r: [0, 0, -5], c: [2, 0, 0], h: [10, 0, -8], v: 0 }, 13: { r: [-4, 0, 4], c: [-2, 0, 0], h: [6, 0, 8], w: 0.1, v: 0 }, 17: { r: [-50, 0, 0], c: [-8, 0, 0], h: [16, 0, 0], w: 1, v: 0.4 },
    22: BACK, 24: { air: 4, h: [46, 0, 0] }, 26: BACK, 30: BACK
  });
  return o;
}
