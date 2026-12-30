// Three versions of the eye (open, drooping, closed), made with the colors it already has, in the room left by the atlas.
// They change at the same moments as in the animation of the other species that is being used.
// box: the eye in its piece of texture; inside: its colors; line, skin, shade: colors of the eyelid; half, shut: height of the
// eyelid across the eye (0 to 1); smile: the same for a fourth version, closed upwards (kind 3); stern: or one half open with another slant; from: [animation here, animation there] of the attacks; kind: where the other one has its drooping (1) and closed (2) eyes
export function eyes({ tim: T, eye }, out, G, { from: pairs, box: EYE, inside, line: LINE, skin: SKIN, shade: SHADE, half, shut: closed, smile = null, stern = null, kind: KIND = { 20: 1, 30: 2 } }) {
  const [X, Y] = [eye[0][0] + EYE[0], eye[0][1] + EYE[1]], [, , W, H] = EYE, at = (x, y) => 544 + (y * 256 + x >> 1);
  const get = (x, y) => T[at(x, y)] >> (x & 1) * 4 & 15, put = (x, y, c) => { const o = at(x, y), k = (x & 1) * 4; T[o] = T[o] & ~(15 << k) | c << k; };
  const img = Array.from({ length: H }, (_, y) => Array.from({ length: W }, (_2, x) => get(X + x, Y + y))), col = [];
  for (let x = 0; x < W; x++) {
    const ys = [];
    for (let y = 1; y < H; y++) if (inside.includes(img[y][x])) ys.push(y);
    if (ys.length > 2) col.push([x, ys[0], ys.at(-1)]);
  }
  const x0 = col[0][0], x1 = col.at(-1)[0], lid = (line, shut) => {
    const o = img.map((r) => r.slice());
    for (const [x, a, b] of col) {
      const L = Math.round(Math.max(a, Math.min(b - 1, line((x - x0) / (x1 - x0)))));
      for (let y = a; y <= b; y++) if (y < L) o[y][x] = y === L - 1 ? SHADE : SKIN; else if (y < L + 2) o[y][x] = LINE; else if (shut) o[y][x] = SKIN;
    }
    return o;
  };
  [img, lid(half), lid(closed, true), ...smile ? [lid(smile, true)] : [], ...stern ? [lid(stern)] : []].forEach((I, k) => {
    I.forEach((r, y) => r.forEach((c, x) => put(eye[k + 1][0] + x, eye[k + 1][1] + y, c)));
  });
  const from = Object.fromEntries(pairs), swap = (f, k) => ({ f, b: [eye[k + 1][1], eye[k + 1][0] / 4, H, W / 4, Y, X / 4] });
  for (const k in out) {
    const d = G.clips[from[k] || (k < 46 ? k : -1)], L = [];
    let was = -1;
    for (const t of d ? d.tex : []) {
      const q = KIND[t.b[1]] || 0;
      if (q !== was) L.push(swap(t.f, q));
      was = q;
    }
    out[k].tex = L.length ? L : [swap(1, 0)];
  }
}
