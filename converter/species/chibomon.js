// Chibomon: model and texture of our own. The movements are the ones of Botamon, from the disc of Digimon World, on a body
// with a horn of three pieces that swings by itself.
import * as A from "../lib/anim.js";
import { start, file, sizes, world, level, swing, faces, unpack, bytes, voice, picture } from "../lib/soft.js";
import { MODEL, TEXTURE, SKELETON, REST, EYES, MOUTHS, TALK, FIGURES, PALETTE, ICON } from "./chibomon_assets.js";

const BOTAMON = 1, HORN = [2, 3, 4], HAPPY = [11, 42], CRIES = [4, 13, 31];     // Botamon is happy in silence
const STEPS = [2, 3, 4, 27, 35, 36];      // walks and runs: the body hops, and the horn must not stand up at each step
// eyes and mouth of Botamon (place of the piece of texture) -> ours
const EYE = { 0x2a: 0, 0x12: 1, 0x1e: 1, 0x18: 1, 0x24: 2, 0x0c: 2 }, MOUTH = { 0x0c: 0, 0x12: 1, 0x18: 2, 0x1e: 3 };
const BY_HAND = (k) => k < 37 && ![11, 33].includes(k) && TALK[k];      // the mouth was timed for these

export async function build({ dw1 }, step) {
  const [mmd, bones] = await dw1.list.find((x) => x.num === BOTAMON).raw(), G = sizes(A.load(mmd, bones)), sk = bytes(SKELETON), model = unpack(MODEL), M = start(model, sk, REST), out = {};
  const low = (D, c, f) => A.low(D, world(D, c.r[f], c.l[f], c.s[f])), rest = G.clips[0], floor = low(G, rest, 1);
  step(0.5);
  for (const k of Object.keys(G.clips).map(Number)) {
    const g = G.clips[k], c = { N: g.N, r: [], l: [], s: [], loops: g.loops, sounds: HAPPY.includes(k) ? [...CRIES.map((f) => ({ f, s: 817 })), ...g.sounds].sort((a, b) => a.f - b.f) : g.sounds }, want = [], now = [];
    for (let f = 1; f <= g.N; f++) {
      c.r[f] = REST.map((_, b) => b < 2 ? g.r[f][b].slice() : [0, 0, 0]);
      // Botamon is one ball: its first bone moves and turns it, and two bones give it its size
      c.l[f] = REST.map((x, b) => b === 0 ? g.l[f][0].slice() : b === 1 ? x.map((y, i) => y + g.l[f][1][i] - rest.l[1][1][i]) : x.slice());
      c.s[f] = REST.map((_, b) => b === 1 ? g.s[f][1].map((x, i) => Math.round(x * g.s[f][2][i] / 4096)) : [4096, 4096, 4096]);
      want.push(Math.min(2, low(G, g, f) - floor));
      now.push(low(M, c, f));
    }
    level(want, now, c.loops).forEach((y, i) => { c.l[i + 1][1][1] += y; });
    swing(M, c, HORN, STEPS.includes(k) ? { gain: 0.002, most: 0.08 } : { gain: 0.006, most: 0.2 });
    let eyes = g.tex.filter((t) => t.b[0] === 0).map((t) => [t.f, EYE[t.b[1]]]);
    if (k === 0) eyes = [[1, 0], [19, 2], [21, 0]];
    if (HAPPY.includes(k)) eyes = eyes.map(([f, e]) => [f, e === 2 ? 3 : e]);
    out[k] = faces(c, eyes, BY_HAND(k) || g.tex.filter((t) => t.b[0] === 16).map((t) => [t.f, MOUTH[t.b[1]]]), EYES, MOUTHS);
  }
  return { "CHIBOMON.MMD": file(model, out, M.n), "CHIBOMON.TIM": picture(unpack(TEXTURE), bytes(FIGURES), bytes(PALETTE)), "CHIBOMON_skeleton.bin": sk, "CHIBOMON_daily.VHB": await voice(dw1.disc), "icon.tim": bytes(ICON), "digimon.txt": Uint8Array.from(TEXT, (c) => c.charCodeAt(0)) };
}
const TEXT = `# Chibomon, from the model of Pablo Martins; movements and sounds of Botamon
name = Chibomon
body = 1
care = 1
radius = 95
height = 128
type = 1
level = 1
to = 184
bubble = 1 0 -115 0
training = 46 13
mouth = 1 0 -8 -78
# teal and golden egg, with the shape of the first one of the disc: shell and 4 colors of the pattern
egg = 0 0x21A5B9 0xF0C75D 0xE1B856 0xD2A850 0xC99E4B
birth = 110 110 12 8 12 7
`;
