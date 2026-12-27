// Chibimon (DemiVeemon): model and texture of our own. The movements are the ones of Agumon, from the disc of Digimon World,
// moved to his short body; the ears and the tail swing by themselves.
import * as A from "../lib/anim.js";
import { start, file, world, level, swing, faces, unpack, bytes, voice } from "../lib/soft.js";
import { MODEL, TEXTURE, SKELETON, REST, EYES, MOUTHS, TALK } from "./chibimon_assets.js";

// bones: 1 body, 2 chest, 3 head, 4-6 and 7-9 ears, 10 and 11 arms, 12-14 and 15-17 legs, 18-20 tail
const AGUMON = 3, MAP = [1, 3, 4, 0, 0, 0, 0, 0, 0, 6, 10, 15, 16, 17, 19, 20, 21, 0, 0, 0], JAW = 5;
const SIZE = 0.42, EARS = [[4, 5, 6], [7, 8, 9]], TAIL = [18, 19, 20], THIN = [5, 6, 8, 9, 19, 20], HAPPY = [5, 11, 42], LAST = 47;
const EYE = { 0x20: 0, 0x10: 1, 0x18: 2, 0x08: 0 };             // eyes of Agumon (place of the piece of texture) -> ours
const BY_HAND = (k) => k < 37 && ![0, 2, 3, 4, 11, 27, 33, 35, 36].includes(k) && TALK[k];      // the mouth was timed for these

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

export async function build({ dw1 }, step) {
  const [mmd, bones] = await dw1.list.find((x) => x.num === AGUMON).raw(), G = A.load(mmd, bones), sk = bytes(SKELETON), model = unpack(MODEL), M = start(model, sk, REST), out = {};
  // the ends of the ears and of the tail do not hold the body up
  const solid = { ...M, V: M.V.map((v, b) => THIN.includes(b) ? [] : v) }, low = (D, c, f) => A.low(D, world(D, c.r[f], c.l[f])), floor = low(G, G.clips[0], 1);
  step(0.4);
  for (const k of Object.keys(G.clips).map(Number)) {
    if (k > LAST) continue;
    const g = G.clips[k], c = A.transfer(M, G, MAP, g, SIZE);
    // Agumon goes into the ground when he lies down, and with a head this big it would show
    const f = Array.from({ length: c.N }, (_, i) => i + 1);
    level(f.map((i) => Math.min(2, SIZE * (low(G, g, i) - floor))), f.map((i) => low(solid, c, i)), c.loops).forEach((y, i) => { c.l[i + 1][1][1] += y; });
    c.s = c.r.map(() => REST.map(() => [4096, 4096, 4096]));
    EARS.forEach((e, i) => swing(M, c, e, { side: i ? -1 : 1, sway: 0.035, gain: 0.007, most: 0.35 }));
    swing(M, c, TAIL, { sway: 0.05, gain: 0.008, most: 0.35 });
    let eyes = g.tex.map((t) => [t.f, EYE[t.b[1]]]);
    if (!eyes.length || eyes[0][0] > 1) eyes.unshift([1, 0]);
    if (k === 0) eyes = [[1, 0], [13, 2], [15, 0]];
    if (HAPPY.includes(k)) eyes = eyes.map(([f, e]) => [f, e === 2 ? 3 : e]);
    out[k] = faces(c, eyes, BY_HAND(k) || jaw(G, g), EYES, MOUTHS);
  }
  return { "CHIBIMON.MMD": file(model, out, M.n), "CHIBIMON.TIM": unpack(TEXTURE), "CHIBIMON_skeleton.bin": sk, "CHIBIMON_daily.VHB": await voice(dw1.disc), "digimon.txt": Uint8Array.from(TEXT, (c) => c.charCodeAt(0)) };
}
const TEXT = `# Chibimon (DemiVeemon), from the model of Pablo Martins; movements of Agumon, sounds of Koromon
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
