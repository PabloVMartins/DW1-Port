// Versions of a mouth drawn by us, kept in a free part of the texture and copied over the mouth of the model.
// box: [x, y, width, height] of the mouth in the texture (x and width in multiples of 4); room: where the versions go, side by side;
// palette: row of its colors, that gets ours in the entries of `colors` ({ letter: [entry, red, green, blue] }); erase: { colors,
// width, rows: [first, last] } of the line of the closed mouth; drawings: { row: letters }, from the middle of the face outwards.
// Version 0 is the mouth of the model. Returns swap(frame, version).
export function mouths(T, { box: [X, Y, W, H], room: [RX, RY], palette, colors, erase, drawings }) {
  const at = (x, y) => 544 + (y * 256 + x >> 1), get = (x, y) => T[at(x, y)] >> (x & 1) * 4 & 15;
  const put = (x, y, c) => { const o = at(x, y), k = (x & 1) * 4; T[o] = T[o] & ~(15 << k) | c << k; };
  for (const [i, r, g, b] of Object.values(colors)) {
    const o = 20 + (palette * 16 + i) * 2, c = r | g << 5 | b << 10;
    if (T[o] | T[o + 1]) throw new Error("no room for the colors of the mouth");
    T[o] = c & 255; T[o + 1] = c >> 8;
  }
  const own = Array.from({ length: H }, (_, y) => Array.from({ length: W }, (_2, x) => get(X + x, Y + y))), skin = own.map((r) => r.slice());
  for (let x = 0; x < erase.width; x++) for (let y = erase.rows[1]; y >= erase.rows[0]; y--) if (erase.colors.includes(skin[y][x])) skin[y][x] = skin[y + 1][x];
  [own, ...drawings.map((D) => skin.map((r, y) => r.map((c, x) => colors[D[y]?.[x]]?.[0] ?? c)))].forEach((I, k) => I.forEach((r, y) => r.forEach((c, x) => {
    if (get(RX + k * W + x, RY + y)) throw new Error("no room for the mouth");
    put(RX + k * W + x, RY + y, c);
  })));
  return (f, k) => ({ f, b: [RY, (RX + k * W) / 4, H, W / 4, Y, X / 4] });
}
