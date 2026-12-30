// Attacks of Tailmon made by hand (see lib/puppet.js for the channels). The effect of a technique has its own clock on the disc and does
// not look at the animation, so each blow is made to fall on the frame of its effect, as in the species of the disc that have it.

import { slerp } from "../lib/borrow.js";

// HIT: that frame; the leap and the hit of Neko Punch are the ones of its line in src/platform/finishers.c
export const HIT = { jab: 9, dive: 23, cry: 11, cutter: 15, spin: 24, storm: 25, leap: 32, punch: 39 };

const TAU = Math.PI * 2;
const both = (L, R) => ({ ...Object.fromEntries(Object.entries(L).map(([k, v]) => ["L" + k, v])), ...Object.fromEntries(Object.entries(R).map(([k, v]) => ["R" + k, v])) });
const sounds = (blow, first) => [...(first ? [{ f: first, s: 0x436 }] : []), { f: blow, s: 0x437 }];

// P: the puppet. Returns { number of the animation: animation }
export function attacks(P, whirl) {
  const out = {}, feet = P.home.Lf, F = P.facing;
  // guard of a boxer, a straight arm, and an arm drawn back
  const ready = { u: [0.62, 0.62, -0.45], g: [-0.02, -0.42, -0.9], p: [-0.6, 0.3, -0.7] }, straight = { u: [0.2, 0.1, -0.97], g: [-0.06, 0, -1], p: [-0.2, 0.98, 0] }, drawn = { u: [0.72, 0.3, 0.62], g: [0.5, 0.05, -0.62], p: [-0.5, 0.8, 0.2] };

  // ---- Sonic Jab: left, right, and the right arm stays there
  out[46] = P.act({ N: 27, sounds: sounds(HIT.jab - 1, 2) }, {
    1: "rest",
    3: { ...both(ready, drawn), r: [10, 16, 0], h: [-6, -14, 0], b: [0, 8, 6], f: feet },
    5: F({ ...both(straight, drawn), r: [14, 24, 0], h: [-8, -22, 0], b: [0, 6, -12] }),
    7: { ...both(ready, drawn), r: [10, 20, 0], h: [-6, -18, 0], b: [0, 8, -6] },
    [HIT.jab]: F({ ...both(drawn, straight), r: [20, -28, 0], h: [-12, 26, 0], b: [0, 6, -26], Lf: feet, Rf: feet }),
    14: F({ ...both(drawn, straight), r: [21, -29, 0], h: [-13, 27, 0], b: [0, 6, -27] }),
    19: { ...both(ready, ready), r: [8, -6, 0], h: [-4, 5, 0], b: [0, 5, -8] },
    27: "rest"
  });

  // ---- Buster Dive: goes down on four legs, pushes herself off and flies at the enemy with the claws ahead, to land there. She goes as far
  // as the ones of the disc that have it
  const go = (f) => { const K = [[1, 0], [20, 0], [HIT.dive, -190], [32, -800], [46, -800]], i = Math.max(0, K.findIndex(([x]) => x >= f) - 1), [a, p] = K[i], [b, q] = K[i + 1]; return Math.round(p + (q - p) * (f - a) / (b - a)); };
  const four = { r: [62, 0, 0], h: [-50, 0, 0], b: [0, 30, 14], f: [32, feet[1], 8], a: 0, s: [38, 0, -82], e: 0, k: [0.7, 0.1, 1], w: 1, t: [26, 0, 8, 0, 1] };
  const fly = F({ r: [86, 0, 0], h: [-70, 0, 0], b: [0, -34, 0], f: [20, -112, 62], a: 80, w: 0, u: [0.42, 0.34, -0.84], g: [-0.03, 0.06, -1], p: [-0.2, 0.98, 0], t: [2, 0, 1, 0, 1] });
  out[47] = P.act({ N: 46, sounds: sounds(HIT.dive - 1, 6), root: { r: Array(47).fill([[0, 0, 0]]), l: Array.from({ length: 47 }, (_, f) => [[0, 0, f ? go(f) : 0]]) } }, {
    1: { ...P.home, w: 0, s: four.s, e: 0 },
    8: { ...four, b: [0, 24, 8], r: [54, 0, 0], h: [-44, 0, 0] },
    12: four,
    18: { ...four, b: [0, 36, 24], r: [58, 0, 0], h: [-46, 0, 0] },
    20: { ...four, b: [0, 22, 0], w: 0.6 },
    [HIT.dive]: { ...fly, b: [0, -20, 0], f: [24, -70, 58] },
    26: fly, 31: { ...fly, b: [0, -20, 0] },
    34: { ...four, w: 1, b: [0, 34, 8], e: 0 },
    38: { ...four, r: [50, 0, 0], h: [-40, 0, 0], b: [0, 28, 8] },
    46: { ...P.home, w: 0, s: four.s, e: 0 }
  });

  // ---- War Cry: draws breath with the paws on the chest, and cries with the arms open and the chest out
  const breath = { u: [0.66, 0.66, -0.34], g: [-0.6, -0.34, -0.72], p: [0, 0.1, 1] }, open = (x) => ({ u: [0.95, 0.12 - x, 0.22], g: [0.66, -0.62 - x, -0.34], p: [-0.3, 0.3, -0.9] });
  const cry = { ...open(0), r: [-12, 0, 0], h: [-16, 0, 0], b: [0, 6, 4], f: [feet[0] + 6, feet[1], feet[2]], t: [58, 0, 6, 0, 1] };
  out[48] = P.act({ N: 41, sounds: sounds(HIT.cry - 1, 2) }, {
    1: "rest", 6: { ...breath, r: [20, 0, 0], h: [14, 0, 0], b: [0, 16, 4], f: feet, t: [10, 0, 4, 0, 1] }, 8: { ...breath, r: [22, 0, 0], h: [16, 0, 0], b: [0, 18, 4], f: feet },
    [HIT.cry]: cry, ...Object.fromEntries(Array.from({ length: 9 }, (_, i) => [13 + 2 * i, { ...cry, ...open(i % 2 ? 0.05 : 0), h: [-16 + (i % 2 ? 2 : -1), 0, 0] }])),
    31: cry, 41: "rest"
  });

  // ---- Wind Cutter: holds the wind over the head, on the raised paw, and throws it
  const aim = { u: [0.4, 0.3, -0.86], g: [0.1, -0.1, -1], p: [-0.4, 0.9, 0] }, high = (x) => ({ u: [0.84, -0.5, x], g: [0.42, -0.9, x], p: [-0.2, 0, -0.98] });
  out[49] = P.act({ N: 34, sounds: sounds(HIT.cutter - 1, 2) }, {
    1: "rest", 5: { ...both(aim, high(0.1)), r: [-6, -16, 0], h: [-6, 14, 0], b: [0, 4, 6] }, 9: { ...both(aim, high(0.22)), r: [-9, -20, 0], h: [-8, 18, 0], b: [0, 6, 9] },
    13: { ...both(aim, high(0.3)), r: [-12, -24, 0], h: [-8, 22, 0], b: [0, 10, 12], f: feet },
    16: F({ ...both(drawn, straight), r: [24, 26, 0], h: [-14, -24, 0], b: [0, 8, -16], f: feet }),
    22: F({ ...both(drawn, straight), r: [25, 27, 0], h: [-15, -25, 0], b: [0, 8, -17] }),
    34: "rest"
  });

  const away = { u: [0.86, 0.4, 0.3], g: [0.8, 0.3, 0.5], p: [-0.5, 0.86, 0] };
  // ---- Spinning Shot: turns on the spot with the arms open, faster and faster, stops at the enemy and throws the whirlwind with both paws
  const wide = { u: [0.97, 0.1, -0.1], g: [0.98, -0.06, -0.1], p: [0, 1, 0] }, TURNS = 3, S0 = 5;
  const turned = (f) => { const x = Math.max(0, Math.min(1, (f - S0) / (HIT.spin - 1 - S0))); return 360 * TURNS * (x < 0.4 ? x * x / 0.8 : x < 0.85 ? x - 0.2 : 0.65 + (x - 0.85) - (x - 0.85) ** 2 / 0.3) / 0.725; };
  const shot = F({ u: [0.34, 0.12, -0.92], g: [-0.02, -0.1, -1], p: [-0.2, 0.98, 0], r: [18, 0, 0], h: [-14, 0, 0], b: [0, 10, -14], f: feet, t: [14, 0, 4, 0, 1] });
  const spin = { 1: "rest", 4: { ...both({ u: [0.8, 0.5, -0.3], g: [-0.5, 0, -0.85], p: [0, 0.4, 0.9] }, away), r: [10, 0, 0], h: [-6, 0, 0], b: [0, 14, 0], t: [10, 0, 4, 0, 1] }, 8: { ...both(wide, wide), r: [6, 0, 0], h: [0, 0, 0], b: [0, 2, 0], t: [6, 0, 2, 0, 1] }, 19: { ...both(wide, wide), r: [6, 0, 0], h: [0, 0, 0], b: [0, 2, 0], t: [6, 0, 2, 0, 1] }, [HIT.spin]: shot, 34: { ...shot, b: [0, 11, -15] }, 44: "rest" };
  for (let f = 1; f <= 44; f++) { const y = Math.round(turned(f) * 100) / 100, step = f > S0 && f < HIT.spin; spin[f] = { ...(spin[f] === "rest" ? P.home : spin[f]), yaw: f >= HIT.spin ? 360 * TURNS : y, ...(step ? { Lf: [feet[0], feet[1] - 7 * (f % 2), feet[2]], Rf: [feet[0], feet[1] - 7 * ((f + 1) % 2), feet[2]] } : {}) }; }
  out[50] = P.act({ N: 44, sounds: sounds(HIT.spin - 1, 3) }, spin);

  // ---- Confused Storm: draws circles in the air with both paws, throws them up when the storm comes and holds it there
  const round = (f) => { const a = (f - 8) / 12 * TAU; return { u: [0.8, 0.24 - 0.22 * Math.cos(a), -0.52], g: [0.16 + 0.34 * Math.sin(a), -0.3 + 0.36 * Math.cos(a), -0.86], p: [-0.2, 0.7, -0.6], r: [4, 5 * Math.sin(a), 0], h: [-4, 0, 6 * Math.sin(a)], b: [0, 6, 0] }; };
  const raised = (x) => ({ u: [0.78, -0.58 - x, -0.12], g: [0.34, -0.9, -0.24], p: [-0.2, 0, -0.98], r: [-10, 0, 0], h: [-18, 0, 0], b: [0, -2, 2], t: [54, 0, 8, 0, 1] });
  out[51] = P.act({ N: 54, sounds: sounds(HIT.storm - 1, 2) }, {
    1: "rest", ...Object.fromEntries([8, 10, 12, 14, 16, 18, 20].map((f) => [f, round(f)])), 22: { ...breath, r: [16, 0, 0], h: [4, 0, 0], b: [0, 16, 0], t: [12, 0, 4, 0, 1] },
    [HIT.storm]: raised(0), 29: raised(0.06), 33: raised(0), 37: raised(0.06), 41: raised(0), 54: "rest"
  });

  // ---- Neko Punch: whirls the left arm (`whirl`: the movement of World 2, frames 1 to HIT.leap), leaps and strikes with that paw and the whole body behind it
  const load = { ...both({ u: [0.66, 0.2, 0.72], g: [0.3, -0.5, -0.8], p: [-0.5, 0.6, -0.5] }, aim), r: [22, 34, 0], h: [-14, -30, 0], b: [0, 8, 0], f: feet, a: 20, t: [22, 0, 8, 0, 1] };
  const lunge = F({ ...both(straight, drawn), r: [44, -20, 0], h: [-34, 16, 0], b: [0, -40, -20], Rf: [24, -78, 46], Lf: [24, -92, 10], Ra: 60, La: 30, t: [4, 0, 2, 0, 1] });
  out[52] = P.act({ N: 58, sounds: sounds(HIT.punch - 1, 3) }, {
    1: load, [HIT.leap]: load,
    35: { ...load, r: [38, 30, 0], h: [-28, -26, 0], b: [0, -38, -14], Rf: [24, -78, 44], Lf: [24, -90, 14], Ra: 60, La: 30 },
    [HIT.punch]: lunge, 44: { ...lunge, b: [0, -34, -22] },
    48: { ...both(ready, ready), r: [24, -4, 0], h: [-16, 3, 0], b: [0, 18, -8], f: feet, a: 0, t: [16, 0, 4, 0, 1] },
    58: "rest"
  });
  const from = HIT.leap - 2, to = HIT.leap + 2;
  for (let f = 1; f < to; f++) {
    const g = Math.min(f, whirl.N), k = f <= from ? 0 : (f - from) / (to - from), w = k * k * (3 - 2 * k);
    out[52].r[f] = out[52].r[f].map((r, b) => b ? slerp(whirl.r[g][b], r, w, whirl.r[g][b]) : r);
    out[52].l[f] = out[52].l[f].map((l, b) => b ? l.map((x, i) => Math.round(whirl.l[g][b][i] * (1 - w) + x * w)) : l);
  }
  return out;
}
