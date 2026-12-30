// Movements of Tailmon made by hand, for a cat that stands up, with big gloves (see lib/puppet.js for the channels)
import * as A from "../lib/anim.js";
import { puppet } from "../lib/puppet.js";

const ARMS = [[3, 4, 5], [6, 7, 8]], LEGS = [[9, 10, 11], [12, 13, 14]];
// body and skull, taken as ellipsoids: bone, middle and size in the standing pose
const SOLID = [[1, [0, -100, -1], [38, 52, 35]], [2, [0, -188, -4], [60, 44, 56]]];

export function moves(M, G, out, idle) {
  const rest = { r: idle.r[1], l: idle.l[1] }, P = puppet(M, { rest, arms: ARMS, legs: LEGS, tail: [15, 16, 17, 18, 19], head: 2, idle }), W0 = P.W0;
  const solids = SOLID.map(([b, c, r]) => ({ b, c: A.ap(A.tr(W0[b].M), c.map((x, i) => x - W0[b].t[i])), r, M: A.tr(W0[b].M) }));
  // how deep the glove of an arm is in the body or in the head
  const inside = (W, i) => {
    let deep = 0;
    for (const { b, c, r, M: R0 } of solids) {
      const B = A.mul(W[b].M, R0), T = A.tr(B), o = A.ap(W[b].M, c).map((x, j) => x + W[b].t[j]);
      for (const g of ARMS[i].slice(1)) for (const p of M.V[g]) { const q = A.ap(W[g].M, p).map((x, j) => x + W[g].t[j] - o[j]), z = A.ap(T, q), k = Math.hypot(z[0] / r[0], z[1] / r[1], z[2] / r[2]); deep = Math.max(deep, (1 - k) * Math.min(...r)); }
    }
    return deep;
  };
  const kept = (q) => ({ N: out[q].N, loops: out[q].loops, sounds: out[q].sounds });
  const frames = (N, f) => Object.fromEntries(Array.from({ length: N }, (_, i) => [i + 1, f(i + 1)]));

  // the everyday movements that keep the arms of Agumon
  for (const q of [5, 17, 21, 22, 23, 24, 25, 28, 41, 44]) if (out[q]) out[q] = P.loosen(out[q], inside);

  // ---- tired, ill or dizzy: the gloves hang ahead of her, too heavy
  const hang = { u: [0.5, 0.85, -0.2], g: [0.42, 0.12, -0.88], p: [-0.3, 0.9, 0.3] }, low = { u: [0.5, 0.86, -0.12], g: [0.44, 0.2, -0.85] };
  for (const q of [1, 18, 34]) out[q] = P.wave(out[q], { 1: hang, 11: low, 21: hang });
  // ill or hurt: one hand on the belly
  const sore = { Lu: [0.62, 0.75, -0.25], Lg: [-0.72, 0.02, -0.7], Lp: [0, 0.1, 1] };
  out[14] = P.wave(out[14], { 1: { ...hang, ...sore }, 11: { ...low, ...sore, Lg: [-0.72, 0.1, -0.7] }, 21: { ...hang, ...sore } });

  // ---- walking: each arm goes with the leg of the other side
  const swing = (q, wide, u, g) => {
    const c = out[q], z = (f, b) => A.world(M, c.r[f], c.l[f])[b].t[2], d = Array.from({ length: c.N }, (_, i) => z(i + 1, 11) - z(i + 1, 14)), top = Math.max(...d.map(Math.abs));
    const one = (n, s) => ({ [n + "u"]: [u[0], u[1], u[2] - wide * 0.45 * s], [n + "g"]: [g[0] - 0.12 * s, g[1] - 0.1 * s, g[2] - wide * 0.55 * s], [n + "p"]: [-0.6, 0.7, 0.3] });
    out[q] = P.wave(c, frames(c.N, (f) => ({ ...one("L", d[f - 1] / top), ...one("R", -d[f - 1] / top) })));
  };
  swing(2, 1, [0.62, 0.78, -0.05], [0.58, 0.52, -0.3]);
  swing(35, 1, [0.62, 0.78, -0.05], [0.58, 0.52, -0.3]);
  swing(3, 0.45, [0.5, 0.82, -0.2], [0.45, 0.1, -0.85]);

  // ---- running on four legs, as a cat: the hind legs push together, she flies stretched, lands on one hand after the other and gathers
  const T = 12, step = G.clips[4].l[13][0][2] / T, reachL = -98, reachR = -92;
  const root = { r: G.clips[4].r, l: frames(13, (f) => [[0, 0, Math.round(step * (f - 1) - 1e-6)]]) };
  // the paws pull back on the ground, up to under the shoulders, and come back low and in front of the chest
  const run = {
    1: { r: [76, 0, 0], h: [-66, 0, 0], b: [0, 20, 0], f: [30, -32, -2], a: 0, t: [22, 0, -6, 0, 1], p: [0, 0.8, 0.6], k: [0.5, 0.2, 1], Ls: [34, -26, -88], Le: 10, Rs: [36, -26, -82], Re: 14 },
    2: { f: [30, -39, 40], a: 20, Ls: [32, -28, -96], Le: 5, Rs: [34, -28, -90], Re: 9 },
    3: { f: [28, -46, 60], a: 60 },
    4: { r: [80, 0, 0], h: [-72, 0, 0], b: [0, 14, 0], f: [26, -62, 68], a: 80, t: [6, 0, 2, 0, 1], Ls: [30, -14, -108], Le: 0, Rs: [32, -28, -102], Re: 2 },
    5: { Ls: [28, 0, reachL], Le: 0, Rs: [30, -14, -104], Re: 0 },
    6: { Ls: [28, 0, reachL - step], Rs: [28, 0, reachR], Re: 0 },
    7: { r: [86, 0, 0], h: [-78, 0, 0], b: [0, 13, 0], f: [26, -58, 58], a: 60, t: [12, 0, 5, 0, 1], Ls: [28, 0, reachL - 2 * step], Le: 0, Rs: [28, 0, reachR - step] },
    8: { Ls: [36, -14, -30], Le: 24, Rs: [28, 0, reachR - 2 * step], Re: 0 },
    9: { Ls: [42, -25, -56], Le: 26, Rs: [36, -14, -26], Re: 24 },
    10: { r: [83, 0, 0], h: [-75, 0, 0], b: [0, 16, 0], f: [28, -48, 22], a: 20, t: [18, 0, -2, 0, 1], Ls: [40, -26, -74], Le: 20, Rs: [42, -25, -52], Re: 26 },
    11: { Ls: [37, -25, -82], Le: 15, Rs: [40, -26, -70], Re: 20 },
    12: { f: [30, -42, -14], a: -10, Rs: [38, -25, -75], Re: 18 }
  };
  run[13] = run[1];
  for (const q of [4, 36]) out[q] = P.act({ N: 13, loops: out[q].loops, sounds: [{ f: 2, s: out[q].sounds[0].s }, { f: 6, s: out[q].sounds[0].s }], root }, run);

  // ---- upset: turns her face away with the arms crossed, and only the foot and the tail say how much
  const crossed = { Lu: [0.6, 0.72, -0.4], Lg: [-0.78, 0.02, -0.62], Lp: [0, 0.35, 0.95], Ru: [0.68, 0.55, -0.55], Rg: [-0.72, -0.12, -0.68], Rp: [0, 0.2, 0.98] };
  const tap = (f) => f > 16 && f < 52 && (f - 16) % 12 < 8 ? ((f - 16) % 4 < 2 ? -24 : 0) : 0;
  const upset = frames(61, (f) => ({ Ra: tap(f), t: [50, 35 * Math.sin((f - 10) * 0.42), 4, 14 * Math.sin((f - 10) * 0.42 - 0.8), f < 10 ? f / 10 : f > 52 ? (61 - f) / 9 : 1] }));
  Object.assign(upset[1], { u: "rest", g: "rest", p: "rest", h: [0, 0, 0], r: [0, 0, 0], b: [0, 0, 0] });
  Object.assign(upset[11], crossed, { h: [6, 0, 0], r: [6, 0, 0] });
  Object.assign(upset[17], crossed, { h: [-14, 48, 0], r: [-5, 10, 0] });
  Object.assign(upset[34], crossed, { h: [-14, 48, 0], r: [-5, 10, 0] });
  Object.assign(upset[38], { h: [-6, 22, 0] });       // looks from the corner of the eye, and away again
  Object.assign(upset[43], { h: [-6, 22, 0] });
  Object.assign(upset[47], crossed, { h: [-16, 52, 0], r: [-6, 12, 0] });
  Object.assign(upset[52], crossed, { h: [-16, 52, 0], r: [-6, 12, 0] });
  Object.assign(upset[61], { u: "rest", g: "rest", p: "rest", h: [0, 0, 0], r: [0, 0, 0], b: [0, 0, 0] });
  out[7] = P.act({ N: 61, sounds: out[7].sounds }, upset);

  // ---- eating: takes the food from the hand of the tamer at frame 11, as the game expects, and carries it to the mouth
  const held = { Ru: [0.72, 0.36, -0.6], Rg: [-0.66, -0.5, -0.56], Rp: [-0.2, -0.4, 0.9] }, down = { Lu: [0.55, 0.83, -0.05], Lg: [0.42, 0.88, -0.2], Lp: [-0.9, 0.3, 0.2] };
  const bite = { h: [16, 0, 0], r: [5, 0, 0] }, chew = { h: [2, 0, 5], r: [2, 0, 0] };
  out[8] = P.act(kept(8), {
    1: "rest",
    6: { ...down, Ru: [0.6, 0.5, -0.65], Rg: [0.1, 0, -1], Rp: [0, -0.9, 0.2], h: [8, 0, 0], r: [4, 0, 0] },
    11: { ...down, Ru: [0.3, 0.25, -0.92], Rg: [0, -0.12, -1], Rp: [0, -1, 0.1], h: [4, 0, 0], r: [14, 0, 0] },
    20: { ...down, ...held, h: [0, 0, 0], r: [2, 0, 0] },
    26: { ...held, ...chew }, 29: { ...held, ...bite }, 32: chew, 35: { h: [4, 0, -5] }, 38: chew, 41: { ...down, ...held, ...bite }, 44: { ...chew, ...held, ...down },
    51: "rest"
  });

  // ---- sleeping: goes down on four legs, walks in a circle and lies down curled, with the chin on the paws
  const N9 = 70, a0 = 4, a1 = 44, low9 = 18, rad = Math.PI / 180, mix = (a, b, k) => a.map((x, i) => x + (b[i] - x) * k), soft = (x) => { const t = Math.max(0, Math.min(1, x)); return t * t * (3 - 2 * t); };
  const turned = (f) => { const x = Math.max(0, Math.min(1, (f - a0) / (a1 - a0))); return 360 * (x < 0.5 ? 2 * x * x * 0.4 + x * 0.6 : 1 - (2 * (1 - x) * (1 - x) * 0.4 + (1 - x) * 0.6)); };
  // place of a foot while she turns: four frames on the same spot of the ground, four in the air to the next one. s: side; returns out, ahead, up
  const walk = (f, phase, s, x, z) => {
    const k = ((f - a0 + phase) % 8 + 8) % 8, at = (q, mid) => { const a = (turned(mid) - turned(q)) * rad; return [s * (Math.cos(a) * s * x + Math.sin(a) * z), -Math.sin(a) * s * x + Math.cos(a) * z]; };
    const last = f - k + (k < 4 ? 0 : 3), P = k < 4 ? at(f, f - k + 1.5) : mix(at(last, f - k + 1.5), at(f - k + 8, f - k + 9.5), (k - 3) / 5);
    return [...P, k < 4 ? 0 : Math.sin((k - 3) / 5 * Math.PI) * Math.min(1, (f - a0) / 3, (a1 - f) / 3)];
  };
  const nap = { 1: { ...P.home, w: 0 } }, feet = P.home.Lf, wag = P.home.t;
  // she crouches during the first half of the turn
  for (let f = a0; f <= a1; f++) {
    const c = soft((f - a0) / (low9 - a0)), d = (f - low9) / (a1 - low9), at = mix(feet, [30, -32, 20], c), over = -46 * (1 - soft((f - a0 - 2) / (low9 - a0 - 3)));
    const [lx, lz, ly] = walk(f, 0, -1, 40, -66), [rx, rz, ry] = walk(f, 4, 1, 40, -66), [hx, hz, hy] = walk(f, 4, -1, at[0], at[2]), [kx, kz, ky] = walk(f, 0, 1, at[0], at[2]);
    nap[f] = {
      r: [78 * c, 0, 3 * c * Math.sin((f - a0) * Math.PI / 4)], h: [-62 * c, -22 * Math.min(1, (f - a0) / 3, (a1 - f) / 3), 0], b: [0, 28 * c + 8 * Math.max(0, d), 0], t: mix(wag, [-24, -14, 13, -14, 1], c), k: [0.7, 0.1, 1], w: soft((f - a0) / 9),
      Ls: [lx, -24 * ly + over, lz], Rs: [rx, -24 * ry + over, rz], Le: 14 * ly * c, Re: 14 * ry * c, Lf: [hx, at[1] - 14 * hy, hz], Rf: [kx, at[1] - 14 * ky, kz], a: 0
    };
  }
  for (let f = 1; f <= N9; f++) nap[f] = { ...(nap[f] || {}), yaw: turned(f) };
  const curl = { r: [84, 0, 8], h: [-72, 28, 14], b: [0, 57, 6], Ls: [16, 0, -88], Rs: [24, 0, -80], e: 0, f: [44, -31, 2], a: 0, t: [-34, 50, 14, 42, 1] };
  Object.assign(nap[51], { ...curl, h: [-60, 10, 4], b: [0, 46, 4], r: [80, 0, 4], t: [-30, 20, 12, 30, 1] });
  Object.assign(nap[57], curl);
  Object.assign(nap[63], curl, { b: [0, 55, 6] });
  Object.assign(nap[N9], curl);
  out[9] = P.act({ N: N9, sounds: [{ f: 5, s: out[9].sounds[0].s }, { f: 53, s: out[9].sounds[1].s }] }, nap);

  // ---- in the toilet: both fists ahead, trembling with the effort
  const push = (x) => ({ u: [0.66, 0.68, -0.35 + x], g: [-0.12, -0.12 + x, -1], p: [-0.8, 0.5, 0] });
  out[10] = P.wave(out[10], { 1: "rest", 8: push(0), 13: push(0.05), 16: push(0), 19: push(0.07), 22: push(0), 25: push(0.07), 28: push(0), 32: push(0), 44: push(0), 51: "rest" });

  // ---- happy: the paws go up one after the other, as the cat that calls luck
  const lucky = (k) => ({ u: [0.8, 0.05, -0.5], g: [0.28, -0.62 - 0.12 * k, -0.6 + 0.3 * k], p: [0, 0.6, -0.8] }), one = (n, v) => Object.fromEntries(Object.entries(v).map(([k, x]) => [n + k, x]));
  const waits = { u: [0.7, 0.6, -0.35], g: [0.1, 0.1, -0.98], p: [-0.5, 0.85, 0] };
  out[11] = P.wave(out[11], {
    1: "rest", 8: { ...one("L", waits), ...one("R", waits) }, 14: { ...one("L", waits), ...one("R", lucky(1)) }, 17: one("R", lucky(0)), 20: { ...one("L", waits), ...one("R", lucky(1)) },
    27: { ...one("L", lucky(1)), ...one("R", waits) }, 30: one("L", lucky(0)), 33: { ...one("L", lucky(1)), ...one("R", waits) }, 39: { ...one("L", lucky(1)), ...one("R", lucky(1)) }, 43: { ...one("L", lucky(0)), ...one("R", lucky(0)) }, 51: "rest"
  });

  // ---- startled: both paws jump in front of her, open
  const boo = { u: [0.85, 0.2, -0.48], g: [0.36, -0.45, -0.8], p: [0, 0.8, -0.5] }, wary = { u: [0.72, 0.5, -0.45], g: [0.15, 0, -0.98], p: [-0.2, 0.95, 0] };
  out[12] = P.wave(out[12], { 1: "rest", 9: boo, 17: { ...boo, g: [0.42, -0.36, -0.82] }, 25: wary, 34: wary, 41: "rest" });

  // ---- refuses: one arm on the belly, the other paw says no
  const no = (x) => ({ Lu: [0.65, 0.72, -0.35], Lg: [-0.66, 0.1, -0.74], Lp: [0, 0.2, 0.95], Ru: [0.7, 0.3, -0.65], Rg: [x, -0.5, -0.8], Rp: [0, 0.8, -0.5] });
  out[13] = P.wave(out[13], { 1: "rest", 9: no(0.1), 13: no(0.55), 17: no(0), 21: no(0.55), 25: no(0), 29: no(0.55), 33: no(0.2), 41: "rest" });

  // ---- hungry: sits on the ground and rubs the belly
  const rub = (x, y) => ({ Lu: [0.62, 0.76, -0.2], Lg: [-0.74, 0.12 + y, -0.66], Lp: [0, 0.1, 1], Ru: [0.7, 0.66, -0.32], Rg: [-0.66 + x, -0.1 - y, -0.74], Rp: [0, 0.1, 1] });
  const sit = { r: [-6, 0, 0], h: [16, 0, 0], b: [0, 46, 10], f: [32, -17, -24], a: -72, t: [-22, 14, 8, 20, 1] };
  out[15] = P.act(kept(15), {
    1: "rest", 3: { g: [0.55, 0.2, -0.75] }, 5: { ...rub(0, 0), r: [14, 0, 0], h: [6, 0, 0], b: [0, 16, 4], f: "rest", a: 0, t: [10, 6, 0, 8, 0.6] }, 8: { f: [32, -28, -18], a: -30 }, 11: { ...rub(0, 0), ...sit },
    15: { ...rub(0.08, 0.08), h: [20, 0, 6], r: [-4, 0, 2] }, 18: { ...rub(0.1, 0), h: [18, 0, 0] }, 22: { ...rub(0, -0.08), h: [20, 0, -6], r: [-4, 0, -2] }, 26: { ...rub(0, 0), ...sit },
    29: { f: [32, -28, -18], a: -30 }, 32: { ...rub(0, 0), r: [16, 0, 0], h: [4, 0, 0], b: [0, 16, 4], f: "rest", a: 0, t: [10, 6, 0, 8, 0.6] }, 37: "rest"
  });

  // ---- needs the toilet: holds it with both hands behind
  const hold = (x) => ({ u: [0.72, 0.62, 0.42], g: [-0.5, 0.42 + x, 0.76], p: [-0.3, 0.2, -0.95] });
  out[16] = P.wave(out[16], { 1: "rest", 4: { u: [0.85, 0.5, 0.2], g: [0.45, 0.45, 0.75] }, 8: hold(0), 12: hold(0.05), 16: hold(-0.05), 19: hold(0.05), 24: hold(0), 27: { u: [0.85, 0.5, 0.2], g: [0.45, 0.45, 0.75] }, 31: "rest" });

  // ---- unhappy: looks at the ground, with the paws together
  const sad = (x) => ({ u: [0.55, 0.8, -0.35], g: [-0.22, 0.42, -0.88], p: [-0.5, 0.8, 0.3], h: [24 + x, 0, 0], r: [9 + x / 2, 0, 0], b: [0, 1, 0], t: [-28, 0, 10, 4, 1] });
  out[19] = P.act({ N: 50, loops: [{ s: 10, e: 50, c: 255 }], sounds: out[19].sounds }, { 1: "rest", 10: sad(0), 20: { ...sad(3), h: [27, 10, 0] }, 30: sad(0), 40: { ...sad(3), h: [27, -10, 0] }, 50: sad(0) });

  // ---- pushing: straight arms ahead, the palms on the wall where Agumon has his, claws up
  const wall = (y) => ({ s: [50, y, -134], e: -84, k: [1, 0.4, 0], h: [-18, 0, 0] });
  out[27] = P.wave(P.loosen(out[27], inside), { 1: wall(-132), 6: wall(-130), 11: wall(-132), 16: wall(-130), 21: wall(-132) });
  for (let f = 1; f <= out[27].N; f++) out[27].l[f][1][2] -= 34;       // her arms are shorter than his: she stands closer

  // ---- guards herself: the claws almost cross in front of the face. The game starts it at the blow, and again on every tick in which
  // she is pushed in the training: as in the originals, the first frame is already the whole guard
  const guard = { Lu: [0.55, 0.4, -0.75], Lg: [-0.36, -0.8, -0.5], Lp: [0, -0.5, 0.86], Ru: [0.42, 0.2, -0.9], Rg: [-0.36, -0.74, -0.58], Rp: [0, -0.5, 0.86], r: [12, 0, 0], h: [6, 0, 0], b: [0, 8, 0], f: "rest" };
  out[37] = P.act({ N: 12, sounds: out[37].sounds }, { 1: { ...guard, b: [0, 11, 5] }, 4: guard, 7: guard, 12: "rest" });
  for (const q of [1, 2, 3, 8, 10, 11, 12, 13, 14, 15, 16, 18, 19, 34, 35, 37]) out[q] = P.loosen(out[q], inside, 5);
  out[7] = P.loosen(out[7], inside, 8);
  // ---- the eyes: 0 open, 1 drooping, 2 closed, 3 stern, from each frame on
  const looks = {
    0: [[1, 0], [19, 2], [21, 0]], 33: [[1, 0], [19, 2], [21, 0]], 1: [[1, 1], [9, 2], [13, 1]], 14: [[1, 1], [9, 2], [13, 1]], 18: [[1, 1], [9, 2], [13, 1]], 34: [[1, 1], [9, 2], [13, 1]], 3: [[1, 1]],
    7: [[1, 0], [12, 3], [38, 0], [44, 3], [54, 0]], 8: [[1, 0], [28, 2], [31, 0], [34, 2], [48, 0]], 9: [[1, 0], [5, 1], [47, 1], [55, 2]], 10: [[1, 0], [13, 2], [30, 0]], 11: [[1, 0], [13, 2], [21, 0], [27, 2], [47, 0]],
    15: [[1, 0], [8, 1], [32, 0]], 16: [[1, 0], [8, 1], [27, 0]], 17: [[1, 0], [6, 1], [20, 2], [24, 1], [44, 0]], 19: [[1, 0], [8, 1]], 25: [[1, 0], [6, 1], [13, 0]], 27: [[1, 3]], 37: [[1, 3], [9, 0]], 40: [[1, 0], [2, 2], [30, 0]],
    41: [[1, 0], [2, 2], [22, 0]], 43: [[1, 0], [2, 2]], 44: [[1, 2], [6, 1], [14, 0]],
    46: [[1, 0], [2, 3], [21, 0]], 47: [[1, 0], [4, 3], [38, 0]], 48: [[1, 0], [3, 2], [10, 3], [33, 0]], 49: [[1, 0], [3, 3], [25, 0]], 50: [[1, 0], [3, 3], [36, 0]], 51: [[1, 0], [6, 1], [21, 2], [24, 3], [44, 0]], 52: [[1, 0], [5, 3], [48, 0]]
  };
  // ---- the mouth, from each frame on: 0 closed, 1 talks, 2 wide, 3 smiles open, 4 sad, 5 small and round
  const talk = {
    1: [[1, 5], [12, 0], [19, 5]], 14: [[1, 4]], 18: [[1, 5], [11, 1], [17, 5]], 34: [[1, 4], [9, 5], [15, 4]], 3: [[1, 5]], 5: [[1, 0], [6, 3], [26, 0]], 7: [[1, 0], [10, 4], [54, 0]],
    8: [[1, 0], [6, 3], [14, 1], [23, 2], [30, 0], [32, 5], [34, 0], [36, 5], [38, 2], [43, 0], [45, 5], [47, 3]], 9: [[1, 0], [5, 1], [12, 0]], 10: [[1, 0], [13, 4], [30, 1], [34, 0], [40, 3], [48, 0]],
    11: [[1, 0], [9, 3], [47, 0]], 12: [[1, 0], [5, 2], [17, 5], [36, 0]], 13: [[1, 0], [9, 4], [36, 0]], 15: [[1, 0], [6, 4], [18, 5], [24, 4], [33, 0]], 16: [[1, 4]], 17: [[1, 0], [14, 1], [17, 2], [26, 1], [29, 0]], 19: [[1, 0], [8, 4]],
    25: [[1, 0], [5, 4]], 27: [[1, 4]], 37: [[1, 4], [9, 0]], 40: [[1, 2], [12, 4]], 41: [[1, 2], [12, 4]], 42: [[1, 0], [10, 3]], 43: [[1, 2], [10, 5]], 44: [[1, 5], [8, 4], [14, 0]],
    46: [[1, 0], [3, 1], [8, 2], [15, 1], [20, 0]], 47: [[1, 0], [5, 1], [21, 2], [34, 0]], 48: [[1, 0], [4, 5], [10, 2], [33, 0]], 49: [[1, 0], [5, 1], [14, 2], [24, 0]],
    50: [[1, 0], [6, 1], [23, 2], [35, 0]], 51: [[1, 0], [9, 5], [24, 2], [43, 0]], 52: [[1, 0], [7, 3], [30, 4], [33, 2], [46, 0]]
  };
  return { P, inside, talk, looks: { clips: Object.fromEntries(Object.keys(out).map((k) => [k, { tex: (looks[k] || [[1, 0]]).map(([f, x]) => ({ f, b: [0, x] })) }])) } };
}
