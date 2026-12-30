// AtlurKabuterimon (MegaKabuterimon there): model, posture, defeat and half of the attacks from Digital Card Battle; the other attacks,
// the guard and the fall on the shell from Digimon World 2, whose model has the same parts. The rest are the movements of Kabuterimon,
// who has the same four arms.
import { convert, sample } from "../lib/own.js";
import * as A from "../lib/anim.js";
import { reroot } from "../lib/order.js";
import { cut, steps, fitter } from "../lib/borrow.js";
import { FIGURES, PALETTE, ICON, TEXT } from "./atlurkabuterimon_assets.js";

// bones: 1 hips, 2 chest and shell, 3 head, 4 jaw, 5-7 and 8-10 lower arms, 11-13 and 14-16 upper arms, 17-19 and 20-22 legs.
// The horn is part of the head: the effect of the finisher looks for its tip there (finishers.c)
const PARENTS = [-1, 0, 1, 2, 1, 4, 5, 1, 7, 8, 1, 10, 11, 1, 13, 14, 0, 16, 17, 0, 19, 20];
const CARDS = [15, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 18, 19, 20, 21];
const WORLD2 = [0, 7, 20, 21, 17, 18, 19, 14, 15, 16, 11, 12, 13, 8, 9, 10, 1, 2, 3, 4, 5, 6];
const SAME = PARENTS.map((_, i) => i + 1);
const MAP = [21, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 22, 23, 24, 25, 26, 27];       // of Kabuterimon
const SCALE = 1.04, SIZE = 0.95;       // SIZE: compared to Kabuterimon
const WAIST = { at: [0, -17, -5], edge: 45, sink: 10 };     // where the chest meets the hips
const WAYS = [[1, 0, 0], [0.8, -0.6, 0], [0.7, 0, -0.7], [0.4, -0.6, -0.7], [0, 0, -1], [0, -0.7, -0.7]];     // where the lower arms go when a leg is in the way
const OUT = [[0, 0, -1], [0.7, 0, -0.7], [0, -0.5, -0.8], [1, 0, 0], [0, -1, 0]];     // the upper ones, out of the shell
const SHELL = 2, HEAD_BONES = [3, 4], ARM_BONES = [[5, 6, 7], [8, 9, 10], [11, 12, 13], [14, 15, 16]], LEG_BONES = [[17, 18, 19], [20, 21, 22]], FEET = [19, 22];
const { stride, ground, clear, hips, hands, belt, pin, plant, hang, inLegs, inShell, unbend, apart, guardWith, join, direct } = fitter({ map: MAP, size: SIZE, tail: [SHELL], head: HEAD_BONES, arms: ARM_BONES, legs: LEG_BONES, hisLoose: [3, 4, 17, 18, 19, 20] });
const KABUTERIMON = 19, WALK = [2, 3, 4, 27, 35, 36];
// attacks that come from Kabuterimon: [number here, number in Kabuterimon]
const FROM_KABUTERIMON = [[52, 50], [53, 51], [54, 53]];
// The effect of a technique has its own clock and does not look at the animation. RELEASE: frame on which it leaves, for each attack
// made here (one after the sound of the blow in the species of the disc that have it; 56 from finishers.c)
const RELEASE = { 46: 12, 48: 18, 49: 20, 50: 26, 51: 15, 55: 12, 56: 39 };

const index = (m, id) => m.clips.findIndex((c) => c.id === id);
// frames that go through poses of several animations: [frame here, animation, frame in the original]
function poses(m, keys) {
  const at = (id, x) => sample(m, m.clips[index(m, id)], x), F = [];
  for (let f = 1, i = 0; f <= keys.at(-1)[0]; f++) {
    while (i < keys.length - 2 && f > keys[i + 1][0]) i++;
    const [a, p, x] = keys[i], [b, q, y] = keys[i + 1], k = (f - a) / (b - a);
    const r = p === q ? at(p, x + (y - x) * k) : at(p, x).map(([t, u], n) => {
      const [t2, u2] = at(q, y)[n], s = u.reduce((z, v, j) => z + v * u2[j], 0) < 0 ? -1 : 1, w = u.map((v, j) => v + (s * u2[j] - v) * k), l = Math.hypot(...w);
      return [t.map((v, j) => v + (t2[j] - v) * k), w.map((v) => v / l)];
    });
    r[0][0][0] = r[0][0][2] = 0;
    F.push(r);
  }
  return F;
}

// The leap of Buster Dive: from the crouch of frame 11 the body tips forward, the horn points at the enemy and the legs trail
// behind; lands crouching where it hits and gets up.
const FLIGHT = { up: 19, level: 23, down: 29, land: 34, rise: 37, height: 190 };
function dive(M, c, guard, floor) {
  const o = { ...c, bytes: undefined, r: c.r.map((f) => f.map((x) => x.slice())), l: c.l.map((f) => f.map((x) => x.slice())) }, { up, level, down, land, rise } = FLIGHT;
  const crouch = { r: c.r[11].map((x) => x.slice()), l: c.l[11].map((x) => x.slice()) }, turn = (r, b, x) => {
    const W = A.world(M, r, crouch.l), P = M.par?.[b] ?? PARENTS[b - 1] + 1, p = P > 0 ? W[P].M : [1, 0, 0, 0, 1, 0, 0, 0, 1], a = x * Math.PI / 180;
    const X = [1, 0, 0, 0, Math.cos(a), -Math.sin(a), 0, Math.sin(a), Math.cos(a)];
    r[b] = A.angles(A.mul(A.mul(A.tr(p), X), A.mul(p, A.rot(r[b]))), r[b]);
  };
  const air = crouch.r.map((x) => x.slice());
  for (const [b, x] of FLYING) turn(air, b, x);
  const mix = (a, b, k, prev) => a.map((x, i) => i ? A.angles(blend(A.quat(x), A.quat(b[i]), k), prev[i]) : x.slice());
  const ease = (f, a, b) => { const k = Math.max(0, Math.min(1, (f - a) / (b - a))); return k * k * (3 - 2 * k); };
  for (let f = 12; f <= c.N; f++) {
    const k = f <= down ? ease(f, up - 1, level) : 1 - ease(f, down, land), g = ease(f, rise, c.N);
    o.r[f] = f <= land ? mix(crouch.r, air, k, o.r[f - 1]) : mix(crouch.r, guard.r, g, o.r[f - 1]);
    o.l[f] = crouch.l.map((l, b) => b ? l.map((x, i) => Math.round(f > land ? x + (guard.l[b][i] - x) * g : x)) : c.l[f][0].slice());
    const t = Math.max(0, Math.min(1, (f - up) / (land - up)));
    // the hips draw the arc; the hands that pass below the ground are bent afterwards (`hands`)
    if (f > up && f < land) o.l[f][1][1] -= Math.round(FLIGHT.height * 4 * t * (1 - t));
    else o.l[f][1][1] += Math.round(floor - A.low(M, A.world(M, o.r[f], o.l[f])) + 1e-6);
  }
  return o;
}
// degrees that each bone turns forward (+) or back in the flight
const FLYING = [[1, 38], [3, -22], [17, 70], [20, 70], [18, -12], [21, -12], [19, 25], [22, 25], [5, 45], [8, 45]];
const blend = (p, q, k) => { const s = p.reduce((z, x, i) => z + x * q[i], 0) < 0 ? -1 : 1, r = p.map((x, i) => x + (s * q[i] - x) * k), l = Math.hypot(...r); return A.qm(r.map((x) => x / l)); };

async function shape({ dw2, dcb, dw1 }) {
  const m = reroot(await dcb.list.find((x) => x.num === 137).load(), CARDS, PARENTS), k = reroot(await dw2.list.find((x) => x.num === 181).load(), WORLD2, PARENTS);
  const own = (id, N, keys) => cut(m, index(m, id), N, keys), two = (id, N, keys) => cut(k, index(k, id), N, keys);
  const blow = (q, first) => [...(first ? [[first, 0x436]] : []), [RELEASE[q] - 1, 0x437]];
  const r = convert(m, {
    0: { frames: own(0, 29, [[1, 0], [29, 42]]), loop: [1, 29] },
    41: { frames: own(5, 43, [[1, 45], [5, 51], [9, 57], [12, 63], [24, 70], [33, 57], [38, 49], [43, 45]]) },
    42: { frames: own(6, 40, [[1, 0], [6, 11], [13, 23], [22, 34], [30, 45], [40, 49]]) },
    43: { frames: own(5, 47, [[1, 0], [8, 11], [16, 22], [24, 32], [30, 45], [34, 51], [38, 57], [47, 70]]) },
    44: { frames: own(5, 35, [[1, 70], [6, 66], [18, 57], [27, 49], [35, 45]]) },
    // all the arms from above
    46: { frames: own(2, 27, [[1, 16], [6, 28], [8, 36], [RELEASE[46] - 1, 46], [18, 60], [27, 64]]), sounds: blow(46), move: steps(27, [[1, 0], [7, 0], [RELEASE[46], -90], [17, -90], [27, 0]]) },
    // crouches and dives at the enemy with the horn ahead (the flight is made in `dive`); it goes as far as HerculesKabuterimon
    47: { frames: own(1, 46, [[1, 0], [8, 15], [16, 30], [21, 34], [46, 34]]), sounds: [[6, 0x436], [19, 0x437]], move: steps(46, [[1, 0], [19, 0], [23, -230], [32, -800], [46, -800]]) },
    50: { frames: own(3, 50, [[1, 0], [9, 32], [19, 64], [RELEASE[50], 76], [40, 79], [50, 84]]), sounds: blow(50, 4) },
    // crouches, raises the horn to the sky, lowers it at the enemy and holds the posture while it shoots
    56: { frames: own(1, 62, [[1, 0], [9, 28], [13, 33], [21, 56], [31, 64], [RELEASE[56] - 2, 88], [52, 105], [62, 100]]), sounds: blow(56, 4) }
  }, { scale: SCALE, moves: 11 });
  const theirs = convert(k, {
    0: { frames: two(0, 2, [[1, 0], [2, 0]]) },
    11: { frames: two(80, 31, [[1, 4], [31, 44]]) },
    37: { frames: two(60, 11, [[1, 7], [5, 17], [11, 23]]) },
    // hit, on the shell, rolls back to her feet
    40: { frames: poses(k, [[1, 10, 0], [3, 10, 5], [7, 21, 3], [11, 22, 0], [14, 22, 6], [19, 90, 0], [27, 90, 3], [34, 90, 11], [38, 90, 21], [45, 90, 29]]) },
    // gets up from the shell, with the same roll
    21: { frames: poses(k, [[1, 22, 0], [5, 22, 6], [11, 90, 0], [19, 90, 3], [25, 90, 11], [29, 90, 21], [35, 90, 29]]) },
    48: { frames: two(50, 36, [[1, 0], [6, 14], [13, 36], [RELEASE[48] - 1, 44], [27, 52], [36, 59]]), sounds: blow(48, 3) },
    // stamps on the ground
    49: { frames: two(80, 36, [[1, 0], [8, 8], [14, 15], [RELEASE[49] - 1, 23], [26, 26], [36, 50]]), sounds: blow(49, 4) },
    51: { frames: two(70, 31, [[1, 8], [9, 33], [RELEASE[51], 45], [21, 54], [31, 66]]), sounds: blow(51) },
    55: { frames: two(60, 47, [[1, 0], [RELEASE[55], 20], [32, 36], [47, 59]]), sounds: [[RELEASE[55] - 1, 0x436]] }
  }, { scale: 0.21 });
  const [gm, gs] = await dw1.list.find((x) => x.num === KABUTERIMON).raw(), G = A.load(gm, gs), K = A.load(theirs.mmd, theirs.sk), M = A.load(r.mmd, r.sk), out = {};
  M.legs = LEG_BONES;
  const mine = M.clips, idle = mine[0], guard = { r: idle.r[1], l: idle.l[1] };
  const rest = { r: idle.r, l: idle.l }, middle = belt(rest, WAIST), waist = (c) => pin(c, middle);
  const shell = (c, below = 10) => clear(M, c, SHELL, [SHELL], 0.8, below, middle);
  const low = (D, c, f, bones) => { const W = A.world(D, c.r[f], c.l[f]); let y = -1e9; for (const b of bones) for (const p of D.V[b]) y = Math.max(y, W[b].M[3] * p[0] + W[b].M[4] * p[1] + W[b].M[5] * p[2] + W[b].t[1]); return y; };
  const all = SAME.filter((b) => !ARM_BONES.flat().includes(b)), floor = low(M, idle, 1, FEET);
  // the shell alone: the biggest piece of the chest
  const skin = m.tris.filter((x) => x.b === SHELL - 1).map((x) => x.p.map((p) => p.map((v) => v * SCALE))), pieces = [];
  for (const x of skin) {
    const mine = new Set(x.map(String)), near = pieces.filter((p) => [...p.at].some((v) => mine.has(v)));
    pieces.push({ at: new Set([...mine, ...near.flatMap((p) => [...p.at])]), all: [x, ...near.flatMap((p) => p.all)] });
    for (const p of near) pieces.splice(pieces.indexOf(p), 1);
  }
  const wall = inShell(SHELL, pieces.sort((p, q) => q.all.length - p.all.length)[0].all);
  const upright = (c) => unbend(M, c, rest, SHELL, [1, ...LEG_BONES.flat()], wall, middle);
  // the feet as far from the ground as in Digimon World 2; the shell only holds the body up when she lies on it
  const world2 = (q, lies = () => false) => {
    const c = K.clips[q], o = upright(waist(A.transfer(M, K, SAME, c))), his = low(K, K.clips[0], 1, FEET), size = SCALE * 162 / (0.21 * 911);
    for (let f = 1; f <= c.N; f++) o.l[f][1][1] += Math.round((lies(f) ? floor - low(M, o, f, all) : floor - Math.max(0, his - low(K, c, f, FEET)) * size - low(M, o, f, FEET)) + 1e-6);
    return o;
  };
  // the hands are longer than the ones of Kabuterimon: the body stands on the feet, and the arms bend when they reach the ground
  const lying = [G.clips[9], G.clips[21]], low4 = ARM_BONES.slice(0, 2), high4 = ARM_BONES.slice(2), knees = inLegs(M, rest, low4);
  const free = (c, k = 0) => high4.reduce((o, L) => apart(M, o, rest, L, wall, OUT, 200), low4.reduce((o, L) => apart(M, k ? hang(M, o, rest, L, k, -260) : o, rest, L, (W, p) => Math.max(knees(W, p), wall(W, p)), WAYS, 144), c));
  // on the shell and in the air: the legs out of the shell as well, and the hands on the ground
  const roll = (c) => hands(M, free(LEG_BONES.reduce((o, L) => apart(M, o, rest, L, wall, OUT, 200), c)));
  const stand = (c, g) => lying.includes(g) ? c : hips(M, c, rest, G, g, G.clips[0], 0.45);
  const bring = (c) => free(hands(M, plant(M, shell(stand(ground(M, waist(A.transfer(M, G, MAP, c, SIZE)), G, c, ARM_BONES.flat()), c)), rest, G, c, G.clips[0])), lying.includes(c) ? 0 : 0.8);
  // the crest does not go through the shell when she looks up
  const nod = (c) => unbend(M, c, rest, 3, [3], wall, () => rest.l[1][3]);
  // Kabuterimon has the same movement under several numbers: made once
  const done = {}, once = (kind, c, make) => { const k = kind + JSON.stringify([c.r, c.l, c.loops]), o = (done[k] ||= make()); return { ...c, bytes: o.bytes, r: o.r.map((x) => x && x.slice()), l: o.l.map((x) => x && x.slice()) }; };
  for (const q in G.clips) if (q < 46) out[q] = once(lying.includes(G.clips[q]) ? 1 : 0, G.clips[q], () => nod(bring(G.clips[q])));
  for (const [to, from] of FROM_KABUTERIMON) out[to] = free(hands(M, shell(upright(nod(bring(G.clips[from]))))));
  for (const q of WALK) out[q] = once(2 + (q === 3), G.clips[q], () => free(hands(M, shell(stride(M, out[q], rest, G, G.clips[q], G.clips[0], 0.9))), q === 3 ? 0.8 : 0.4));
  for (const c of Object.values(out)) for (const p of c.loops) if (p.e <= c.N) for (let b = 1; b < M.n; b++) { c.r[p.e][b] = c.r[p.s][b].slice(); c.l[p.e][b] = c.l[p.s][b].slice(); }
  for (const q of [0, 33]) out[q] = { ...idle, bytes: undefined, sounds: out[q].sounds };
  // thrown as far as Kabuterimon, but she stops when she lies still
  const thrown = (c, q, stop) => { const far = G.clips[q], to = far.l[far.N][0], from = far.l[1][0]; c.l.forEach((l, f) => { const z = 1 - Math.max(0, Math.min(1, (f - 2) / (stop - 2))); l[0] = to.map((x, i) => Math.round((from[i] + (x - from[i]) * (1 - z * z)) * SIZE + 1e-6)); }); return c; };
  out[40] = { ...join(M, thrown(roll(world2(40, (f) => f > 5 && f < 36)), 40, 14), guard, 2, 6, false), sounds: G.clips[40].sounds };
  out[21] = { ...join(M, roll(shell(world2(21, (f) => f < 27))), { r: rest.r[1], l: rest.l[1] }, 0, 6, false), sounds: out[21].sounds };
  out[41] = { ...join(M, thrown(mine[41], 41, 12), guard, 3, 7, false), sounds: G.clips[41].sounds };
  out[42] = { ...join(M, free(mine[42]), guard, 2, 7, false), sounds: G.clips[42].sounds };
  out[43] = { ...join(M, mine[43], guard, 3, 0, false), sounds: G.clips[43].sounds };
  out[44] = { ...join(M, mine[44], guard, 0, 7, false), sounds: G.clips[44].sounds };
  // she lies down on her front, as after the defeat
  const down = join(M, out[9], { r: out[43].r[47], l: out[43].l[47] }, 0, 20, false), N9 = down.N, end = floor - low(M, down, N9, all);
  // the body goes down with the legs on the ground, not held up by the hands
  for (let f = 1; f < N9; f++) down.l[f][1][1] += Math.round(floor - end * Math.max(0, (f - N9 + 20) / 20) - low(M, down, f, all) + 1e-6);
  const bent = hands(M, down);
  const above = (W, p) => Math.max(0, floor - Math.max(...p.map((x) => x[1])));
  out[9] = { ...LEG_BONES.reduce((o, L) => apart(M, o, rest, L, above, [[0, 1, 0]], 72), bent), sounds: out[9].sounds };
  out[11] = { ...join(M, shell(world2(11)), guard, 3, 6, false), sounds: G.clips[11].sounds };
  // guards with the four arms: the upper hands in front of the forehead, the lower ones in front of the jaw, from the first
  // frame on: the game starts it at the blow
  const cover = (c) => ARM_BONES.reduce((o, L) => high4.includes(L) ? guardWith(M, o, L, 3, [112, -60, -54], [-0.6, -0.1, -0.65], 1) : guardWith(M, o, L, 3, [96, 95, -55], [-0.5, 0, -0.8], 1), c);
  out[37] = { ...cover(free(shell(world2(37)))), sounds: G.clips[37].sounds };
  // she crouches without the hop of the original
  mine[47] = hands(M, dive(M, direct(M, mine[47], 1, 11), guard, floor));
  mine[56] = direct(M, mine[56], 1, 13);
  for (const q of [46, 47, 50, 56]) out[q] = join(M, q === 47 || q === 56 ? hands(M, free(mine[q])) : free(mine[q]), guard, 3, q === 56 ? 9 : 7, false);
  for (const q of [48, 49, 51, 55]) out[q] = join(M, free(shell(world2(q))), guard, 3, 8, false);
  return { M, G, r, out };
}

// discs: { dw1, dw2, dcb: {disc, list} }. Returns { file name: bytes }. The voice is the one of Kabuterimon (`body`).
export async function build(discs, step) {
  const { M, r, out } = await shape(discs), T = r.tim;
  step(0.7);
  const hex = (h) => Uint8Array.from(h.match(/../g), (x) => parseInt(x, 16)), px = hex(FIGURES);
  for (let y = 0; y < 32; y++) T.set(px.subarray(y * 16, y * 16 + 16), 544 + (96 + y) * 128 + 112);
  T.set(hex(PALETTE), 500);
  return { "ATLURKABUTERIMON.MMD": A.save(M, out), "ATLURKABUTERIMON.TIM": T, "ATLURKABUTERIMON_skeleton.bin": r.sk, "icon.tim": hex(ICON), "digimon.txt": Uint8Array.from(TEXT, (c) => c.charCodeAt(0)) };
}
