// YukimiBotamon: the model of Botamon, from the disc of Digimon World, with a rounder body, two balls in the place of the ears and
// a texture of our own. The skeleton, the movements and the sounds stay the ones of Botamon.
import * as A from "../lib/anim.js";
import { file, sizes, unpack, bytes, voice, picture } from "../lib/soft.js";
import { shape, normals, smooth, tmd, resize, sub, unit } from "../lib/mold.js";
import { TEXTURE, FIGURES, PALETTE, ICON } from "./yukimibotamon_assets.js";
import { EGG } from "./yukimibotamon_egg.js";

const SIZE = 0.9;      // of Botamon
const BOTAMON = 1, FLOOR = 44, EAR = { at: [47, -56, 3], r: 25, rings: 8, sides: 12 };
// Place in our texture, with the same halves on both sides: half a turn around the body, from the face to the back, is 192 pixels
// wide, and the body from top to bottom is 96 high
const TURN = 191, TOP = -48, TALL = 95 / 92;
// pieces of the texture that are swapped (place in the texture of Botamon -> ours): eyes and mouths
const EYE = { 0x2a: 0, 0x0c: 1, 0x12: 2, 0x18: 3, 0x1e: 4, 0x24: 5 }, MOUTH = { 0x0c: 0, 0x12: 1, 0x18: 2, 0x1e: 3 };
const swap = (b) => b[0] === 0 ? [96, EYE[b[1]] * 7, 28, 7, 37, 4] : [0, 48 + MOUTH[b[1]] * 4, 24, 4, 56, 0];

// the ears of Botamon go into the body, which has full shoulders there
function body(mmd) {
  const S = shape(mmd);
  for (const p of S.V) if (p[1] < -10 && Math.abs(p[0]) > 20) {
    const q = [p[0] / 70, (p[1] - 8) / 58, p[2] / 67], k = (Math.hypot(...q) + Math.sqrt(Math.hypot(...q.map((x) => x * x)))) / 2;
    p.forEach((x, i) => { p[i] = i === 1 ? 8 + (x - 8) / k : x / k; });
  }
  return smooth(S, FLOOR);
}
function ear(side) {
  const V = [], T = [], { at, r, rings, sides } = EAR, id = (i, j) => i * sides + j % sides;
  for (let i = 0; i <= rings; i++) for (let j = 0; j < sides; j++) {
    const a = Math.PI * i / rings, b = 2 * Math.PI * j / sides;
    V.push([side * at[0] + r * Math.sin(a) * Math.cos(b), at[1] - r * Math.cos(a), at[2] + r * Math.sin(a) * Math.sin(b)]);
  }
  for (let i = 0; i < rings; i++) for (let j = 0; j < sides; j++) {
    if (i) T.push([id(i, j), id(i, j + 1), id(i + 1, j)]);
    if (i < rings - 1) T.push([id(i, j + 1), id(i + 1, j + 1), id(i + 1, j)]);
  }
  return { V, T, N: V.map((p) => unit(sub(p, [side * at[0], at[1], at[2]]))) };
}
const around = ([x, y, z]) => [Math.round(Math.atan2(Math.abs(x), -z) / Math.PI * TURN), Math.max(0, Math.min(95, Math.round((y - TOP) * TALL)))];
// plain fur, darker below: a column of the back of the texture
const ball = ([, y], [nx]) => [150 + Math.round(20 * nx), Math.round(30 + 50 * (y - EAR.at[1] + EAR.r) / (2 * EAR.r))];

export async function build({ dw1 }, step) {
  const [mmd, bones] = await dw1.list.find((x) => x.num === BOTAMON).raw(), G = sizes(A.load(mmd, bones)), B = body(mmd);
  step(0.5);
  for (const c of Object.values(G.clips)) c.tex = c.tex.map((t) => ({ f: t.f, b: swap(t.b) }));
  const model = tmd([[{ ...B, N: normals(B), uv: around }, ...[1, -1].map((s) => ({ ...ear(s), uv: ball }))]], SIZE);
  return { "YUKIMIBOTAMON.MMD": file(model, resize(G.clips, SIZE), G.n), "YUKIMIBOTAMON.TIM": picture(unpack(TEXTURE), bytes(FIGURES), bytes(PALETTE)), "YUKIMIBOTAMON_skeleton.bin": bones.slice(), "YUKIMIBOTAMON_daily.VHB": await voice(dw1.disc), "icon.tim": bytes(ICON), "egg.tim": unpack(EGG), "digimon.txt": Uint8Array.from(TEXT, (c) => c.charCodeAt(0)) };
}
const TEXT = `# YukimiBotamon, from the model, the movements and the sounds of Botamon
name = YukimiBotamon
body = 1
care = 1
type = 1
level = 1
to = 188
bubble = 2 0 -90 0
mouth = 2 0 20 -65
# lilac egg with bluish spots, drawn in egg.tim; these colors are for a disc egg, when that file is missing
egg = 0 0xBEC6F4 0x9CACDC 0x8C9CD0 0x7C8EC4 0x6E80B6
`;
