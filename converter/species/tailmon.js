// Tailmon (Gatomon there): model, posture and falls from Digimon World 2; victory from Rumble Arena, whose model has the same parts.
// The attacks (tailmon_attacks.js; the whirl of Neko Punch is from World 2) and the everyday movements (tailmon_moves.js) are ours, some of these over the steps of Agumon.
import { convert } from "../lib/own.js";
import * as A from "../lib/anim.js";
import { qmul } from "../lib/psx.js";
import { reroot } from "../lib/order.js";
import { cut, steps, fitter } from "../lib/borrow.js";
import { ik } from "../lib/fix.js";
import { eyes } from "../lib/eyes.js";
import { mouths } from "../lib/mouths.js";
import { picture, bytes } from "../lib/soft.js";
import { moves } from "./tailmon_moves.js";
import { attacks } from "./tailmon_attacks.js";
import { FIGURES, PALETTE, ICON, TEXT } from "./tailmon_assets.js";

// bones: 1 body, 2 head and ears, 3-5 and 6-8 arms, 9-11 and 12-14 legs, 15-19 tail
const PARENTS = [-1, 0, 0, 2, 3, 0, 5, 6, 0, 8, 9, 0, 11, 12, 0, 14, 15, 16, 17];
const WORLD2 = [0, 13, 7, 8, 9, 10, 11, 12, 1, 2, 3, 4, 5, 6, 14, 15, 16, 17, 18];
const MAP = TEXT.match(/^map = (.*)$/m)[1].trim().split(/\s+/).map(Number);       // of Agumon
const ARENA = [1, 4, 3, 12, 0, 2, 11, 0, 9, 0, 10, 7, 0, 8, 13, 14, 15, 16, 18];       // of the model of Rumble Arena, turned to face as this one
const SCALE = 0.21, SIZE = 1, AGUMON = 3;       // SIZE: compared to Agumon
const TAIL = [15, 16, 17, 18, 19], ARMS = [[3, 4, 5], [6, 7, 8]], LEGS = [[9, 10, 11], [12, 13, 14]];
const { ground, clear, hands, join } = fitter({ map: MAP, size: SIZE, tail: TAIL, head: [2], arms: ARMS, legs: LEGS, hisLoose: [3, 4] });
const other = fitter({ map: ARENA, size: SIZE, tail: TAIL, head: [2], arms: ARMS, legs: LEGS, hisLoose: [4, 5, 6, 13, 14, 15, 16, 17, 18, 19] });

const EYE = [8, 4, 40, 30], EYE_TRIANGLE = 679;       // place of the eye in its piece of texture; x and width in multiples of 4

// The mouth: half of it, as the texture is mirrored: talking, wide, open smile, sad, small and round. o: line, d: inside, t and l: tongue, f: fang
const MOUTH = {
  box: [92, 51, 20, 16], room: [0, 112], palette: 8, erase: { colors: [0, 1, 2, 3, 5, 7, 10], width: 19, rows: [0, 13] },
  colors: { o: [11, 6, 4, 5], d: [12, 15, 4, 7], t: [13, 27, 13, 15], l: [14, 29, 18, 19], f: [15, 31, 31, 31] },
  drawings: [
    { 4: "ooo", 5: "dddoo", 6: "ddddoo", 7: "lldddo", 8: "tttldo", 9: "ttttoo", 10: "oooo" },
    { 2: "ooooooo", 3: "dddddddoo", 4: "ddddddfffdo", 5: "dddddddffddo", 6: "dddddddfdddo", 7: "dddddddddddo", 8: "lllddddddddo", 9: "ttttlldddddo", 10: "ttttttlddddo", 11: "tttttttdddo", 12: "ttttttttoo", 13: "oooooooo" },
    { 4: ".............oo", 5: "ooo........oodo", 6: "dddooooooooddo", 7: "ddddddddfffddo", 8: "dddddddddfddo", 9: "lllldddddddo", 10: "ttttttldddo", 11: "tttttttldo", 12: "tttttttoo", 13: "ooooooo" },
    { 6: "ooooo", 7: "...ooooo", 8: ".......ooo", 9: ".........o" },
    { 5: "ooo", 6: "dddo", 7: "ddddo", 8: "lltdo", 9: "ttto", 10: "ooo" }
  ]
};

const index = (m, id) => m.clips.findIndex((c) => c.id === id);
// Rumble Arena looks to the other side
function about(m) {
  const n = m.bones.length;
  for (const c of m.clips) for (let f = 0; f < c.n; f++) for (let b = 0; b < n; b++) if (m.bones[b].parent < 0) {
    const o = (f * n + b) * 10, T = c.trs, q = qmul([0, 1, 0, 0], [...T.subarray(o + 3, o + 7)]);
    T[o] = -T[o]; T[o + 2] = -T[o + 2]; T.set(q, o + 3);
  }
  return m;
}

// Her legs are shorter than the ones of Agumon, and she covers the same ground: while a foot is down it goes back exactly as much as the
// body goes forward, around the middle of its step, and in the two frames around it reaches that place.
const NEAR = -8;
function stay(M, c, his) {
  const T = c.N - 1, o = { ...c, bytes: undefined, r: c.r.map((f) => f.map((x) => x.slice())), l: c.l.map((f) => f.map((x) => x.slice())) }, W = [], w = (f) => W[(f % T + T) % T];
  for (let f = 0; f < T; f++) W.push(A.world(M, c.r[f + 1], c.l[f + 1]));
  const D = his.l[c.N][0][2], root = (f) => his.l[(f % T + T) % T + 1][0][2] + D * Math.floor(f / T);
  o.l.forEach((l, f) => { l[0] = his.l[f][0].slice(); });
  for (const L of LEGS) {
    const a = L[2], y = W.map((x) => Math.max(...M.V[a].map((p) => A.ap(x[a].M, p)[1])) + x[a].t[1]), down = (f) => y[(f % T + T) % T] > NEAR, fix = Array(T).fill(null);
    const z = (f) => w(f)[a].t[2] + root(f);
    for (let f = 0; f < T; f++) {
      if (!down(f) || down(f - 1)) continue;
      let e = f;
      while (down(e + 1) && e < f + T) e++;
      let mid = 0;
      for (let q = f; q <= e; q++) mid += z(q) / (e - f + 1);
      for (let q = f; q <= e; q++) fix[q % T] = mid - z(q);
    }
    for (let f = 0; f < T; f++) {
      let d = fix[f];
      if (d === null) { const n = [[1, 2 / 3], [2, 1 / 3]].flatMap(([q, k]) => [f - q, f + q].map((h) => [fix[(h % T + T) % T], k])).filter((x) => x[0] !== null); d = n.length ? n[0][0] * n[0][1] : 0; }
      const t = W[f][a].t;
      if (d) ik(M, o, f + 1, L, [t[0], t[1], t[2] + d], W[f][a].M);
    }
    for (const b of L) o.r[c.N][b] = o.r[1][b].slice();
  }
  return o;
}

// The height of a borrowed movement comes from whatever is lowest, and her gloves are longer than her legs: she would stand in the air. Here
// it comes from the feet and the body, following Agumon when he jumps (`jumps`); the body moves softly and the feet do the rest.
const STANDS = [1, 2, ...LEGS.flat()];
function settle(M, c, G, his, jumps) {
  const o = { ...c, bytes: undefined, r: c.r.map((f) => f.map((x) => x.slice())), l: c.l.map((f) => f.map((x) => x.slice())) }, N = c.N, round = c.loops.some((p) => p.s === 1 && p.e === N);
  const low = (X, W, B) => Math.max(...B.flatMap((b) => X.V[b].map((p) => A.ap(W[b].M, p)[1] + W[b].t[1]))), feet = LEGS.flat().map((b) => MAP[b - 1]).filter((b) => G.V[b].length);
  const goal = [], need = [];
  for (let f = 1; f <= N; f++) {
    const air = jumps ? low(G, A.world(G, his.r[f], his.l[f]), feet) : 0;
    goal[f] = air < -4 ? air : 0;
    need[f] = goal[f] - low(M, A.world(M, c.r[f], c.l[f]), STANDS);
  }
  const at = (f) => need[round ? (f - 1 + 3 * (N - 1)) % (N - 1) + 1 : Math.max(1, Math.min(N, f))];
  for (let f = 1; f <= N; f++) {
    let s = 0;
    for (let q = -3; q <= 3; q++) s += at(f + q) * (4 - Math.abs(q)) / 16;
    if (!round) s += (need[f] - s) * Math.max(0, 1 - Math.min(f - 1, N - f) / 3);
    o.l[f][1][1] += Math.round(s);
    const W = A.world(M, o.r[f], o.l[f]), y = LEGS.map((L) => low(M, W, [L[2]])), most = Math.max(...y);
    LEGS.forEach((L, i) => { const t = W[L[2]].t, d = y[i] > most - 4 || y[i] > goal[f] ? goal[f] - y[i] : 0; if (Math.abs(d) > 0.5) ik(M, o, f, L, [t[0], t[1] + d, t[2]], W[L[2]].M); });
  }
  return o;
}

export async function shape({ dw1, dw2, ra }) {
  const m = reroot(await dw2.list.find((x) => x.num === 233).load(), WORLD2, PARENTS), a = about(await ra.list.find((x) => x.name === "Gatomon").load());
  const two = (id, N, keys) => cut(m, index(m, id), N, keys), arena = (id, N, keys) => cut(a, index(a, id), N, keys);
  const r = convert(m, {
    0: { frames: two(0, 33, [[1, 0], [33, 47]]), loop: [1, 33] },
    40: { frames: [...two(10, 3, [[1, 0], [3, 3]]), ...two(20, 9, [[1, 0], [9, 12]]), ...two(22, 7, [[1, 0], [7, 10]]), ...two(90, 27, [[1, 0], [27, 40]])] },
    43: { frames: [...two(10, 3, [[1, 0], [3, 3]]), ...two(20, 10, [[1, 0], [10, 12]]), ...two(21, 12, [[1, 0], [12, 11]])] },
    52: { frames: two(70, 34, [[1, 0], [7, 8], [17, 24], [18, 10], [25, 24], [26, 10.4], [32, 24], [34, 28]]) }      // whirls the arm, three times and faster each time
  }, { scale: SCALE, moves: 8, spare: { tri: EYE_TRIANGLE, copies: 4, size: EYE.slice(2) } });
  const theirs = convert(a, {
    0: { frames: arena(0, 2, [[1, 0], [2, 0]]) },
    42: { frames: arena(28, 41, [[1, 0], [41, 44]]) }
  }, { scale: 1 });
  const [gm, gs] = await dw1.list.find((x) => x.num === AGUMON).raw(), G = A.load(gm, gs), K = A.load(theirs.mmd, theirs.sk), M = A.load(r.mmd, r.sk), out = {};
  const mine = M.clips, idle = mine[0], guard = { r: idle.r[1], l: idle.l[1] };
  const bring = (c) => clear(M, hands(M, ground(M, A.transfer(M, G, MAP, c, SIZE), G, c, [])), TAIL[0], TAIL, 1.4);
  const share = -A.world(M, guard.r, guard.l)[1].t[1] / -A.world(K, K.clips[0].r[1], K.clips[0].l[1])[1].t[1];
  const hers = (c) => clear(M, hands(M, other.ground(M, A.transfer(M, K, ARENA, c, share), K, c, [])), TAIL[0], TAIL, 1.4);
  for (const q in G.clips) if (q < 46) out[q] = bring(G.clips[q]);
  for (const q of [1, 2, 3, 5, 7, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 22, 23, 24, 25, 34, 35]) if (out[q]) out[q] = clear(M, settle(M, out[q], G, G.clips[q], ![2, 3, 35].includes(q)), TAIL[0], TAIL, 1.4);
  for (const q of [2, 3, 35]) out[q] = clear(M, settle(M, stay(M, out[q], G.clips[q]), G, G.clips[q], false), TAIL[0], TAIL, 1.4);
  for (const q of [0, 33]) out[q] = { ...idle, bytes: undefined, sounds: out[q].sounds };
  // the game only adds up the movements: what the last frame of a loop lacks to be the first one again piles up at every turn
  for (const c of Object.values(out)) for (const p of c.loops) if (p.e <= c.N) for (let b = 1; b < M.n; b++) { c.r[p.e][b] = c.r[p.s][b].slice(); c.l[p.e][b] = c.l[p.s][b].slice(); }
  const { P, inside, looks, talk } = moves(M, G, out, idle);
  const far = G.clips[40], gone = mine[40];
  gone.l.forEach((l, f) => { const k = 1 - Math.max(0, Math.min(1, (f - 2) / 10)); l[0] = far.l[far.N][0].map((x) => Math.round(x * (1 - k * k) * SIZE + 1e-6)); });
  out[40] = { ...join(M, gone, guard, 2, 6, false), sounds: far.sounds };
  out[43] = { ...join(M, mine[43], guard, 2, 0, false), sounds: G.clips[43].sounds };
  out[42] = { ...join(M, hers(K.clips[42]), guard, 3, 7, false), sounds: G.clips[42].sounds.map((s) => ({ ...s, f: Math.min(41, s.f) })) };
  for (const [q, c] of Object.entries(attacks(P, mine[52]))) out[q] = join(M, c, guard, 1, 4, false);
  eyes(r, out, looks, { from: Object.keys(out).map((k) => [k, k]), kind: { 1: 1, 2: 2, 3: 3 }, box: EYE, inside: [3, 4, 5, 6, 7, 8, 9, 10, 11], line: 5, skin: 0, shade: 2, half: (t) => 1 + 17 * t, stern: (t) => 13 - 5 * t, shut: (t) => 16 + 6 * Math.sin(Math.PI * t) });
  for (let i = 0; i < 256; i++) {       // the blue of the ears and the tail becomes the purple of the drawings; the one of the eyes is another
    const o = 20 + i * 2, c = r.tim[o] | r.tim[o + 1] << 8, [x, y, z] = [c & 31, c >> 5 & 31, c >> 10 & 31];
    const to = y === x + 2 && z === x + 9 ? [x + 5, y + 1, z + 2] : x === 15 && y === 16 && z === 20 ? [19, 17, 22] : null;
    if (to) { const n = to[0] | to[1] << 5 | to[2] << 10 | c & 32768; r.tim[o] = n & 255; r.tim[o + 1] = n >> 8; }
  }
  const swap = mouths(r.tim, MOUTH);
  for (const k in out) out[k].tex = [...out[k].tex, ...(talk[k] || [[1, 0]]).filter(([f]) => f <= out[k].N).map(([f, m]) => swap(f, m))].sort((a, b) => a.f - b.f);
  return { M, G, r, out, inside };
}

// discs: { dw1, dw2, ra: {disc, list} }. Returns { file name: bytes }. The voice is the one of Betamon (`voice` in digimon.txt).
export async function build(discs, step) {
  const { M, r, out } = await shape(discs);
  step(0.7);
  return { "TAILMON.MMD": A.save(M, out), "TAILMON.TIM": picture(r.tim, bytes(FIGURES), bytes(PALETTE)), "TAILMON_skeleton.bin": r.sk, "icon.tim": bytes(ICON), "digimon.txt": Uint8Array.from(TEXT, (c) => c.charCodeAt(0)) };
}
