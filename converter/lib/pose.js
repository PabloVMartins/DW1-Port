// Position of each bone in a frame of an animation: {M: matrix with scale, R: rotation, t: position}.
var mv = (M, v) => [M[0] * v[0] + M[1] * v[1] + M[2] * v[2], M[3] * v[0] + M[4] * v[1] + M[5] * v[2], M[6] * v[0] + M[7] * v[1] + M[8] * v[2]];
var mm = (A, B) => {
  const o = new Array(9);
  for (let r = 0; r < 3; r++) for (let c = 0; c < 3; c++) o[r * 3 + c] = A[r * 3] * B[c] + A[r * 3 + 1] * B[3 + c] + A[r * 3 + 2] * B[6 + c];
  return o;
};
var rot = (x, y, z, w) => [1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w), 2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w), 2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)];
function pose(m, trs, f) {
  const nb = m.bones.length, W = new Array(nb);
  for (let b = 0; b < nb; b++) {
    const o = (f * nb + b) * 10, p = W[m.bones[b].parent], r = rot(trs[o + 3], trs[o + 4], trs[o + 5], trs[o + 6]), s = [trs[o + 7], trs[o + 8], trs[o + 9]], l = r.map((x, i) => x * s[i % 3]), t = [trs[o], trs[o + 1], trs[o + 2]];
    W[b] = p ? { M: mm(p.M, l), R: mm(p.R, r), t: mv(p.M, t).map((x, i) => x + p.t[i]) } : { M: l, R: r, t };
  }
  return W;
}
export { pose };
