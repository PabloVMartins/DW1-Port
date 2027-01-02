// Builds the new species from the discs of the player. Runs inside the port (src/platform/converter.c), which provides:
//   rd(disc, position, size)  bytes of a disc image (0 = Digimon World, 1 = Rumble Arena, 2 = Digital Card Battle,
//                             3 = Digimon World 2)
//   sizes                     size of each image (0 = not given)
//   sha1(buffer), save(folder, file, buffer), drop(folder, file), progress(0..1), done(), fail(message)
//   SPECIES                   species.json
import { Disc } from "./lib/disc.js";
import * as dw1 from "./lib/dw1.js";
import * as ra from "./lib/ra.js";
import * as dcb from "./lib/dcb.js";
import * as dw2 from "./lib/dw2.js";
import * as veemon from "./species/veemon.js";
import * as veedramon from "./species/veedramon.js";
import * as aeroveedramon from "./species/aeroveedramon.js";
import * as chicomon from "./species/chicomon.js";
import * as chibimon from "./species/chibimon.js";
import * as garudamon from "./species/garudamon.js";
import * as atlurkabuterimon from "./species/atlurkabuterimon.js";
import * as yukimibotamon from "./species/yukimibotamon.js";
import * as nyaromon from "./species/nyaromon.js";
import * as salamon from "./species/salamon.js";
import * as tailmon from "./species/tailmon.js";
import * as angewomon from "./species/angewomon.js";
import * as gomamon from "./species/gomamon.js";
import * as zurumon from "./species/zurumon.js";
import * as pagumon from "./species/pagumon.js";
import * as demidevimon from "./species/demidevimon.js";
import * as leafmon from "./species/leafmon.js";
import * as minomon from "./species/minomon.js";
import * as wormmon from "./species/wormmon.js";

const RECIPES = { veemon, veedramon, aeroveedramon, chicomon, chibimon, garudamon, atlurkabuterimon, yukimibotamon, nyaromon, salamon, tailmon, angewomon, gomamon, zurumon, pagumon, demidevimon, leafmon, minomon, wormmon }, READERS = { dw1, ra, dcb, dw2 }, ORDER = ["dw1", "ra", "dcb", "dw2"];

class Image {
  constructor(disc, from, to) { this.disc = disc; this.from = from; this.to = to; this.size = to - from; }
  slice(a, b = this.size) { return new Image(this.disc, this.from + a, Math.min(this.to, this.from + b)); }
  async arrayBuffer() { return rd(this.disc, this.from, this.to - this.from); }
}

const discs = {};
async function open(name) {
  if (discs[name]) return;
  const i = ORDER.indexOf(name), disc = await Disc.open(new Image(i, 0, sizes[i]));
  discs[name] = { disc, list: await READERS[name].list(disc) };
}

async function run() {
  const all = JSON.parse(SPECIES), ready = [];
  for (const [k, s] of all.entries()) {
    const step = (p) => progress((k + p) / all.length);
    for (const d of ["dw1", ...s.discs]) await open(d);
    step(0.1);
    const files = await RECIPES[s.recipe].build(discs, step);
    // the result must be the one that was approved: anything else is a damaged or different image
    for (const [name, want] of Object.entries(s.files)) {
      const u = files[name], b = u.buffer.slice(u.byteOffset, u.byteOffset + u.byteLength);
      if (sha1(b) !== want) throw new Error(`${s.name}: ${name} is not the expected one`);
      ready.push([`${s.number}_${s.name}`, name, b]);
    }
    step(1);
  }
  for (const f of ready) save(...f);      // only after everything is right
  // a species that had another name: its old folder has the same number and would be read instead of the new one
  for (const s of all.filter((s) => s.was)) {
    for (const f of Object.keys(s.files)) drop(`${s.number}_${s.was}`, f.replace(s.name.toUpperCase(), s.was.toUpperCase()));
  }
}
run().then(done, (e) => fail(`${e}\n${e.stack || ""}`));
