// Chibimon (DemiVeemon): model and texture of our own. The movements are the ones of Agumon, from the disc of Digimon World,
// moved to his short body; he runs and is happy in hops, with the rhythm of Koromon, who also gives him the voice and the
// steps. The ears and the tail swing by themselves.
import * as A from "../lib/anim.js";
import { start, file, world, level, swing, faces, unpack, bytes, voice, picture } from "../lib/soft.js";
import { MODEL, TEXTURE, SKELETON, REST, EYES, MOUTHS, TALK, FIGURES, PALETTE, ICON } from "./chibimon_assets.js";

// bones: 1 body, 2 chest, 3 head, 4-6 and 7-9 ears, 10 and 11 arms, 12-14 and 15-17 legs, 18-20 tail
const KOROMON = 2, AGUMON = 3, MAP = [1, 3, 4, 0, 0, 0, 0, 0, 0, 6, 10, 15, 16, 17, 19, 20, 21, 0, 0, 0], JAW = 5;
const SIZE = 0.42, HOP = 0.75, EARS = [[4, 5, 6], [7, 8, 9]], TAIL = [18, 19, 20], THIN = [5, 6, 8, 9, 19, 20], HAPPY = [5, 11, 42], LAST = 47;
const WALKS = { 2: 12, 3: 15, 27: 15, 35: 12 }, HOPS = [4, 11, 36, 42], HITS = [40, 41, 43], LEGS = [[12, 13, 14], [15, 16, 17]], STEP = 266;
const EYE = { 0x20: 0, 0x10: 1, 0x18: 2, 0x08: 0 };             // eyes of Agumon (place of the piece of texture) -> ours
const BY_HAND = (k) => k < 37 && ![0, 2, 3, 4, 11, 27, 33, 35, 36, 42].includes(k) && TALK[k];      // the mouth was timed for these

// open as much as the jaw of Agumon
function jaw(G, g) {
  const at = (c, f) => A.quat(c.r[f][JAW]), shut = at(G.clips[0], 1), L = [];
  for (let f = 1; f <= g.N; f++) {
    const a = 2 * Math.acos(Math.min(1, Math.abs(at(g, f).reduce((s, x, i) => s + x * shut[i], 0))));
    const m = a > 0.45 ? 3 : a > 0.25 ? 2 : a > 0.1 ? 0 : 1;       // 1 is the smile of the model
    if (!L.length || L.at(-1)[1] !== m) L.push([f, m]);
  }
  return L;
}

// The hops of Koromon with legs: they bend on the ground, stay behind on the way up and reach for the ground on the way down
function hops(M, K, g) {
  const Y = g.l.map((l) => l && l[1][1]), rest = K.clips[0].l[1][1][1], deg = 2048 / 180, c = { N: g.N, r: [], l: [], loops: g.loops, sounds: [], tex: [] }, want = [];
  for (let f = 1; f <= g.N; f++) {
    const up = Math.max(0, rest - Y[f]), bend = Math.max(0, Math.min(1, (Y[f] - rest) / 29)), air = Math.min(1, up / 50);
    let a = f, z = f;
    while (a > 1 && Y[a - 1] < rest) a--;
    while (z < g.N && Y[z + 1] < rest) z++;
    const way = up && z > a ? 1 - 2 * (f - a) / (z - a) : 0, turn = g.r[f][1][0], spin = Math.abs(turn) > 200;
    // his somersault needs more room than the one of a ball
    const flip = g.r.slice(a, z + 1).some((x) => Math.abs(x[1][0]) > 200), high = Math.round(HOP * up + (flip && up ? 75 * Math.sqrt(1 - way * way) : 0));
    const r = REST.map(() => [0, 0, 0]), set = (b, x, z = 0) => { r[b] = [Math.round(x * deg), 0, Math.round(z * deg)]; };
    set(1, spin ? turn / deg : 14 * bend + 10 * air * way);
    set(3, -8 * bend - 8 * air * way);
    for (const [hip, knee, foot] of LEGS) { set(hip, -45 * bend + 38 * air * way); set(knee, 70 * bend + 14 * air); set(foot, -39 * bend + 12 * air * way); }
    set(10, 30 * bend - 25 * air, 35 * air); set(11, 30 * bend - 25 * air, -35 * air);
    c.r[f] = r; c.l[f] = REST.map((x, b) => b ? x.slice() : g.l[f][0].slice()); c.l[f][1][1] -= high;
    want.push(-high);
  }
  return [c, want];
}

// The neck is a hole that the big head covers: when it leans more than about 35 degrees from the body, the hole shows
function neck(c) {
  const free = 12, room = 30, deg = 180 / Math.PI, Q = [], unit = (q) => { const h = Math.hypot(...q); return q.map((x) => x / h); };
  let far = 0;
  for (let f = 1; f <= c.N; f++) {
    const lean = Math.acos(Math.max(-1, Math.min(1, A.mul(A.rot(c.r[f][2]), A.rot(c.r[f][3]))[4]))) * deg, d = lean - free;
    const k = d > 0 ? (free + d / (1 + d / room)) / lean : 1;
    far = Math.max(far, lean);
    Q[f] = [2, 3].map((b) => {
      let q = A.quat(c.r[f][b]);
      if (q[3] < 0) q = q.map((x) => -x);
      const a = Math.acos(Math.min(1, q[3])), z = a > 1e-4 ? Math.sin(a * k) / Math.sin(a) : k;
      return [q[0] * z, q[1] * z, q[2] * z, Math.cos(a * k)];
    });
  }
  if (far <= free) return c;
  // when he rolls on the ground the head passes from one side to the other: a few frames to do it
  const near = far > 120 ? 3 : 0;
  for (let f = 1; f <= c.N; f++) [2, 3].forEach((b, i) => {
    const sum = [0, 0, 0, 0];
    for (let n = -near; n <= near; n++) Q[Math.max(1, Math.min(c.N, f + n))][i].forEach((x, j) => { sum[j] += x * (near + 1 - Math.abs(n)); });
    c.r[f][b] = A.angles(A.qm(unit(sum)), f > 1 ? c.r[f - 1][b] : [0, 0, 0]);
  });
  return c;
}
// Short legs, quick steps: he covers the same ground as Agumon in each frame
function walk(c, k, g) {
  const o = A.resample(null, c, WALKS[k]), z = (g.l[g.N][0][2] - g.l[1][0][2]) / (g.N - 1);
  for (let f = 1; f <= o.N; f++) o.l[f][0][2] = Math.round(z * (f - 1));
  return o;
}

export async function build({ dw1 }, step) {
  const load = async (n) => A.load(...await dw1.list.find((x) => x.num === n).raw()), G = await load(AGUMON), K = await load(KOROMON), sk = bytes(SKELETON), model = unpack(MODEL), M = start(model, sk, REST), out = {};
  // the ends of the ears and of the tail do not hold the body up
  const solid = { ...M, V: M.V.map((v, b) => THIN.includes(b) ? [] : v) }, low = (D, c, f) => A.low(D, world(D, c.r[f], c.l[f])), floor = low(G, G.clips[0], 1);
  step(0.4);
  for (const k of Object.keys(G.clips).map(Number)) {
    if (k > LAST) continue;
    const g = G.clips[k], own = K.clips[k], hop = HOPS.includes(k), [raw, want] = hop ? hops(M, K, own) : [neck(A.transfer(M, G, MAP, g, SIZE))];
    // Agumon goes into the ground when he lies down, and with a head this big it would show
    const all = Array.from({ length: raw.N }, (_, i) => i + 1);
    level(want || all.map((i) => Math.min(2, SIZE * (low(G, g, i) - floor))), all.map((i) => low(solid, raw, i)), raw.loops, hop ? 40 : 5).forEach((y, i) => { raw.l[i + 1][1][1] += y; });
    const c = WALKS[k] ? walk(raw, k, g) : raw;
    // the sounds of Koromon at the same point of the animation; steps, hits and techniques at the moment of the movement
    if (WALKS[k] || k > 45) c.sounds = c.sounds.map((x) => x.s === 268 ? { ...x, s: STEP } : x);
    else if (HITS.includes(k)) c.sounds = g.sounds.map((x) => ({ ...x, s: own.sounds[0].s }));
    else c.sounds = (own ? own.sounds : []).map((x) => ({ ...x, f: 1 + Math.round((x.f - 1) * (c.N - 1) / (own.N - 1)) }));
    c.s = c.r.map(() => REST.map(() => [4096, 4096, 4096]));
    EARS.forEach((e, i) => swing(M, c, e, { side: i ? -1 : 1, sway: 0.035, ...(WALKS[k] || hop ? { gain: 0.002, most: 0.12 } : { gain: 0.007, most: 0.35 }) }));
    swing(M, c, TAIL, { sway: 0.05, ...(hop ? { gain: 0.002, most: 0.12 } : { gain: 0.008, most: 0.35 }) });
    let eyes = hop ? [] : g.tex.map((t) => [t.f, EYE[t.b[1]]]);
    if (!eyes.length || eyes[0][0] > 1) eyes.unshift([1, 0]);
    if (k === 0) eyes = [[1, 0], [13, 2], [15, 0]];
    if (hop && HAPPY.includes(k)) eyes = c.sounds.filter((x) => x.s === 817).flatMap((x) => [[x.f, 2], [x.f + 9, 0]]), eyes.unshift([1, 0]);
    if (HAPPY.includes(k)) eyes = eyes.map(([f, e]) => [f, e === 2 ? 3 : e]);
    out[k] = faces(c, eyes, BY_HAND(k) || (hop ? [[1, 0], ...c.sounds.filter((x) => x.s === 817).flatMap((x) => [[x.f, 3], [x.f + 9, 0]])] : jaw(G, g)), EYES, MOUTHS);
  }
  return { "CHIBIMON.MMD": file(model, out, M.n), "CHIBIMON.TIM": picture(unpack(TEXTURE), bytes(FIGURES), bytes(PALETTE)), "CHIBIMON_skeleton.bin": sk, "CHIBIMON_daily.VHB": await voice(dw1.disc), "icon.tim": bytes(ICON), "digimon.txt": Uint8Array.from(TEXT, (c) => c.charCodeAt(0)) };
}
const TEXT = `# Chibimon (DemiVeemon), from the model of Pablo Martins; movements of Agumon and hops of Koromon, sounds of Koromon
name = Chibimon
body = 2
care = 2
radius = 100
height = 180
type = 1
level = 2
from = 183
to = 180
bubble = 3 0 -95 0
training = 46 10
mouth = 3 0 -25 -60
`;
