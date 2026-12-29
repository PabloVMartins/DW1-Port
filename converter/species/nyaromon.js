// Nyaromon: the body of Koromon, from the disc of Digimon World, without his ears and with a texture of our own; pointed ears and
// a long tail that swing by themselves. The movements and the sounds are the ones of Koromon.
import * as A from "../lib/anim.js";
import { file, sizes, swing, faces, unpack, bytes, voice, picture } from "../lib/soft.js";
import { shape, normals, smooth, tmd, resize, cross, dot, sub, unit } from "../lib/mold.js";
import { TEXTURE, FIGURES, PALETTE, ICON } from "./nyaromon_assets.js";

const SIZE = 0.9;      // of Koromon
const KOROMON = 2, FLOOR = 68, HAPPY = [11, 42], STEPS = [2, 3, 4, 27, 35, 36];
// bones: 1 and 2 body, as in Koromon; 3 and 4 ears; 5 to 11 tail
const EARS = [3, 4], TAIL = [5, 6, 7, 8, 9, 10, 11];
const EAR = { at: [44, -36, 6], tip: [24, -64, 56], wide: [27, 36], sides: 10 };
// the tail leaves the back, turns to one side and comes back with the thick tip near the ground: place and radius
const PATH = [[0, 14, 84, 9], [0, -4, 112, 10], [14, -9, 138, 10], [40, 0, 154, 11], [70, 16, 150, 12], [95, 32, 128, 13], [111, 42, 98, 16], [118, 47, 64, 15]];
// place in our texture: half a turn around the body, from the face to the back, is 192 pixels wide, and the body 96 high.
// Only the face is drawn: from the column PLAIN on, everything has the same yellow, and the room is for the eyes
const PLAIN = 58, TURN = 191, TOP = -69, TALL = 95 / 137;
// pieces of the texture that are swapped: open, half closed, closed, happy; and closed, open, wide open
const EYES = ["001024081005", "001824081005", "002024081005", "002824081005"], MOUTHS = ["601c18093800", "602518093800", "602e18093800"];
// the ones of Koromon (place in his texture) -> ours
const EYE = { 0x0e: 1, 0x18: 1, 0x2c: 1, 0x22: 2, 0x36: 3, 0x2036: 0 }, MOUTH = { 0x22: 0, 0x0e: 1, 0x18: 2 };

// how far ahead the middle of the face is at each height: with it, what is drawn upright stays upright on the slope of the face
const FACE = [[-69, 20], [-61, 33], [-44, 56], [-13, 77], [14, 97], [51, 76], [63, 40], [69, 20]];
const ahead = (y) => { const i = Math.max(1, FACE.findIndex((p) => p[0] >= y)), [a, b] = FACE[i - 1], [c, d] = FACE[i]; return b + (d - b) * (y - a) / (c - a); };
const around = ([x, y, z]) => [Math.min(PLAIN, Math.round(Math.atan2(Math.abs(x), -z * 97 / ahead(y)) / Math.PI * TURN)), Math.max(0, Math.min(95, Math.round((y - TOP) * TALL)))];
function ear(side) {
  const { tip, wide, sides } = EAR, V = [], T = [], rows = [[0, 1], [0.3, 0.86], [0.65, 0.5]];
  for (const [h, w] of rows) for (let j = 0; j < sides; j++) {
    const a = 2 * Math.PI * j / sides;
    V.push([side * (tip[0] * h + wide[0] * w * Math.cos(a)), tip[1] * h, tip[2] * h + wide[1] * w * Math.sin(a)]);
  }
  const top = V.push([side * tip[0], tip[1], tip[2]]) - 1, turn = (t) => side > 0 ? t : [t[0], t[2], t[1]];
  for (let j = 0; j < sides; j++) {
    const k = (j + 1) % sides;
    for (let i = 0; i < 2; i++) T.push(turn([i * sides + j, (i + 1) * sides + j, i * sides + k]), turn([i * sides + k, (i + 1) * sides + j, (i + 1) * sides + k]));
    T.push(turn([2 * sides + j, top, 2 * sides + k]));
  }
  return { V, T, N: normals({ V, T }), uv: () => [PLAIN, 90] };
}
// a point of the tail, k from 0 to 7, on a curve through all the places
function curve(k) {
  const i = Math.min(PATH.length - 2, Math.max(0, Math.floor(k))), t = k - i, [a, b, c, d] = [-1, 0, 1, 2].map((q) => PATH[Math.max(0, Math.min(PATH.length - 1, i + q))]);
  return b.map((x, j) => x + (c[j] - a[j]) * t / 2 + (2 * a[j] - 5 * x + 4 * c[j] - d[j]) * t * t / 2 + (3 * x - a[j] - 3 * c[j] + d[j]) * t * t * t / 2);
}
function tail(n) {
  const V = [], N = [], T = [], K = [], sides = 8, last = n === PATH.length - 2, o = PATH[n];
  // each piece begins inside the one before, so that no hole shows when it bends; the last one ends in a round tip
  const rows = [[n ? -0.25 : 0, 1], [0.33, 1], [0.67, 1], [1, 1], ...last ? [[1.2, 0.85], [1.36, 0.5], [1.42, 0]] : []];
  for (const [t, w] of rows) {
    const at = (k) => k <= 7 ? curve(Math.max(0, k)) : PATH[7].map((x, j) => x + (j < 3 ? (x - PATH[6][j]) * (k - 7) : 0));
    const p = at(n + t), dir = unit(sub(at(n + t + 0.05), at(n + t - 0.05)).slice(0, 3)), a = unit(cross(dir, [0, 1, 0])), b = cross(dir, a);
    for (let j = 0; j < sides; j++) {
      const q = 2 * Math.PI * (j + 0.5) / sides, out = a.map((x, i) => x * Math.cos(q) + b[i] * Math.sin(q));
      V.push(out.map((x, i) => p[i] + x * p[3] * w - o[i])); N.push(unit(out.map((x, i) => x * w + dir[i] * (1 - w))));
      K.push([192 + Math.round(31 * Math.acos(Math.cos(q)) / Math.PI), Math.max(0, Math.min(95, Math.round((n + t) / 7.42 * 95)))]);
    }
  }
  for (let i = 0; i < rows.length - 1; i++) for (let j = 0; j < sides; j++) {
    const k = (j + 1) % sides, [a, b, c, d] = [i * sides + j, i * sides + k, i * sides + sides + j, i * sides + sides + k];
    T.push([a, c, b], [b, c, d]);
  }
  return { V, T, N, uv: (p, m, i) => K[i] };
}

const turned = ([x, y, z], a) => {
  const c = Math.cos(a), s = Math.sin(a), t = 1 - c;
  return [t * x * x + c, t * x * y - s * z, t * x * z + s * y, t * x * y + s * z, t * y * y + c, t * y * z - s * x, t * x * z - s * y, t * y * z + s * x, t * z * z + c];
};
const FAT = 16;      // room between the middle of the tail and the ground
// The tail straight behind the body: it goes down when the body jumps and up when it falls, each bone a little after the one before.
// When the body turns over, each bone still points where the back was a moment ago, so that the tail draws the circle behind it.
// much: how much of this each frame has; the rest is the tail as it was
function behind(c, much) {
  const P = c.N - 1, round = !much, at = (f) => round ? (f - 1 + 4 * P) % P + 1 : Math.max(1, Math.min(c.N, f));
  const between = (g, f) => { const a = Math.floor(f); return g(a) + (g(a + 1) - g(a)) * (f - a); }, y = (f) => c.l[at(f)][1][1];
  const turns = [0, c.r[1][1][0]];      // of the body, without the jump from half a turn to minus half a turn
  for (let f = 2; f <= c.N; f++) turns[f] = turns[f - 1] + ((c.r[f][1][0] - turns[f - 1] + 2048) % 4096 + 4096) % 4096 - 2048;
  const turn = (f) => turns[at(f)] * Math.PI / 2048;
  const rise = (f) => (y(f - 1) - y(f + 1)) / 2, calm = (g) => (g(-1) + 2 * g(0) + g(1)) / 4;
  for (let f = 1; f <= c.N; f++) {
    const w = round ? 1 : much(f);
    let R = [1, 0, 0, 0, 1, 0, 0, 0, 1], p = PATH[0];
    TAIL.forEach((b, i) => {
      const late = f - 0.7 * i, lag = round ? 0 : between((g) => calm((d) => turn(g + d)), f - 0.5 - 0.4 * i) - turn(f);
      const fall = -0.016 * between((g) => calm((d) => rise(g + d)), late) * (round ? 1 : Math.cos(turn(f))) * (0.4 + 0.1 * i);
      let up = 0.1 + fall + lag + 1.6 * w * (1 - w);
      const step = sub(PATH[i + 1], PATH[i]).slice(0, 3), long = Math.hypot(...step), side = 0.05 * i * Math.sin(2 * Math.PI * (f - 1) / (round ? P : 18) - 0.6 * i);
      if (!round) {      // the end of this bone stays above the ground, seen with the body turned
        const a = turn(f), s = c.s[f][1], high = c.l[f][1][1] + (p[1] * s[1] * Math.cos(a) - p[2] * s[2] * Math.sin(a)) / 4096, need = Math.min(1, (high + FAT) / long);
        if (Math.sin(up + a) < need) up = Math.asin(need) - a - 2 * Math.PI * Math.round((Math.asin(need) - a - up) / 2 / Math.PI);
        c.r[f][b] = c.r[f][b].map((x) => x * (1 - w));
      }
      const to = [Math.sin(side) * Math.cos(up), -Math.sin(up), Math.cos(side) * Math.cos(up)], from = unit(step);
      const t = [0, 1, 2].map((j) => R[j] * to[0] + R[j + 3] * to[1] + R[j + 6] * to[2]), axis = cross(from, t), a = Math.atan2(Math.hypot(...axis), dot(from, t)) * w;
      R = A.mul(R, turned(unit(axis), a));
      p = [0, 1, 2].map((j) => p[j] + R[j * 3] * step[0] + R[j * 3 + 1] * step[1] + R[j * 3 + 2] * step[2]);
      c.r[f][b] = A.angles(A.mul(A.rot(c.r[f][b]), turned(unit(axis), a)), f > 1 ? c.r[f - 1][b] : [0, 0, 0]).map(Math.round);
    });
  }
  if (round) for (const b of TAIL) c.r[c.N][b] = c.r[1][b].slice();      // the game only adds: a difference here would grow in each turn
  return c;
}
// when caressed: two hops and a somersault backwards (frames 34 to 47); the tail is loose from the first hop until she has landed
const ease = (x) => { const t = Math.max(0, Math.min(1, x)); return t * t * (3 - 2 * t); };
const PLAY = (f) => ease((f - 1) / 5) * ease((60 - f) / 9);

export async function build({ dw1 }, step) {
  const [mmd, bones] = await dw1.list.find((x) => x.num === KOROMON).raw(), G = sizes(A.load(mmd, bones)), B = smooth(shape(mmd), FLOOR);
  const model = tmd([[{ ...B, N: normals(B), uv: around }], [ear(1)], [ear(-1)], ...TAIL.map((_, i) => [tail(i)])], SIZE);
  // piece and parent of each bone, and the place of each one in its parent
  const sk = Uint8Array.from([255, 255, 255, 0, 0, 1, 1, 2, 2, 2, ...TAIL.flatMap((b, i) => [3 + i, i ? b - 1 : 2])]);
  const place = [EAR.at, [-EAR.at[0], EAR.at[1], EAR.at[2]], ...TAIL.map((_, i) => PATH[i].slice(0, 3).map((x, j) => x - (i ? PATH[i - 1][j] : 0)))];
  const M = { n: sk.length / 2, par: Array.from({ length: sk.length / 2 }, (_, i) => i ? sk[i * 2 + 1] : 0) }, out = {};
  step(0.5);
  for (const k of Object.keys(G.clips).map(Number)) {
    const g = G.clips[k], c = { N: g.N, r: [], l: [], s: [], loops: g.loops, sounds: g.sounds }, whole = [4096, 4096, 4096];
    for (let f = 1; f <= g.N; f++) {
      c.r[f] = [...g.r[f].slice(0, 3).map((x) => x.slice()), ...place.map(() => [0, 0, 0])];
      c.l[f] = [...g.l[f].slice(0, 3).map((x) => x.slice()), ...place.map((x) => x.slice())];
      c.s[f] = [...g.s[f].slice(0, 3).map((x) => x.slice()), ...place.map(() => whole)];
    }
    const calm = STEPS.includes(k);
    for (const e of EARS) swing(M, c, [e], { gain: 0.002, most: 0.12, sway: 0.02 });
    swing(M, c, TAIL, calm ? { gain: 0.0015, most: 0.08, sway: 0.05 } : { gain: 0.003, most: 0.13, sway: 0.06 });
    if (calm) behind(c);
    else if (HAPPY.includes(k)) behind(c, PLAY);
    let eyes = g.tex.filter((t) => t.b[5] === 2).map((t) => [t.f, EYE[t.b[0] << 8 | t.b[1]]]), mouths = g.tex.filter((t) => t.b[5] === 0).map((t) => [t.f, MOUTH[t.b[1]]]);
    if (HAPPY.includes(k)) eyes = eyes.map(([f, e]) => [f, e === 2 ? 3 : e]);
    if (k === 0 && !eyes.some((x) => x[1])) eyes = [[1, 0], [13, 1], [14, 2], [16, 1], [17, 0]];
    if (!eyes.length || eyes[0][0] > 1) eyes.unshift([1, 0]);
    if (!mouths.length || mouths[0][0] > 1) mouths.unshift([1, 0]);
    out[k] = faces(c, eyes, mouths, EYES, MOUTHS);
  }
  return { "NYAROMON.MMD": file(model, resize(out, SIZE), M.n), "NYAROMON.TIM": picture(unpack(TEXTURE), bytes(FIGURES), bytes(PALETTE)), "NYAROMON_skeleton.bin": sk, "NYAROMON_daily.VHB": await voice(dw1.disc), "icon.tim": bytes(ICON), "digimon.txt": Uint8Array.from(TEXT, (c) => c.charCodeAt(0)) };
}
const TEXT = `# Nyaromon, from the body, the movements and the sounds of Koromon
name = Nyaromon
body = 2
care = 2
type = 1
level = 2
from = 187
# Agumon and Gabumon, as Koromon
to = 3 17
bubble = 2 0 -113 0
mouth = 2 0 24 -86
loose = 3 11
`;
