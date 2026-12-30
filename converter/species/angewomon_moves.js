// Movements of Angewomon made by hand. In her disc she stands with the hips to one side and the knees crossed, and the movements of
// another Digimon brought to that pose twist the legs and the arms; here the body starts straight, with the feet apart.
//
// Each number is a channel with its own keys (as in lib/puppet.js). Lengths are in units of the model, angles in degrees; forward is
// -z and up is -y; for the arms, the legs and the wings the first number points out of the body.
//   b  place of the hips, from where they stand     r  how the whole body turns: forward, to the side, sideways
//   c  the chest, seen from the hips                h  the head, seen from the chest
//   Lu Ru Lg Rg  where the upper arm and the forearm point, seen from the chest      Lt Rt  turn of the hand around the forearm
//   Le Re  how much the hand bends up               Lf Rf  place of the ankle       La Ra  the foot, toes down
//   Lo Ro  the toes, out of the body                Lk Rk  where the knee points: out, down
//   Lp Rp  1: the boot follows the shin, as in a kick
//   w  wings: up, back, how far apart (they beat forward and back)      s  ribbons: how far back the upper and the lower half are
//   d  the hair: 1 hangs from the head, 0 stays along the back
import * as A from "../lib/anim.js";
import { track, basis, align } from "../lib/puppet.js";
import { pose } from "../lib/pose.js";

const D = Math.PI / 180, add = (a, b) => a.map((x, i) => x + b[i]), sub = (a, b) => a.map((x, i) => x - b[i]), dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]], len = (a) => Math.hypot(...a), unit = (a) => { const l = len(a) || 1; return a.map((x) => x / l); };
const X = (a) => { const c = Math.cos(a * D), s = Math.sin(a * D); return [1, 0, 0, 0, c, -s, 0, s, c]; }, Y = (a) => { const c = Math.cos(a * D), s = Math.sin(a * D); return [c, 0, s, 0, 1, 0, -s, 0, c]; }, Z = (a) => { const c = Math.cos(a * D), s = Math.sin(a * D); return [c, -s, 0, s, c, 0, 0, 0, 1]; };
const mul = (...m) => m.reduce(A.mul), turn = ([x, y, z]) => mul(Y(y), X(x), Z(z)), spin = (u, a) => A.qm([...u.map((x) => x * Math.sin(a * D / 2)), Math.cos(a * D / 2)]);
const ARMS = [[6, 7, 8, 9], [10, 11, 12]], LEGS = [[25, 26, 27], [28, 29, 30]], WINGS = [[13, 14, 15, 16], [17, 18, 19, 20]], RIBBONS = [[21, 22], [23, 24]], SIDE = [1, -1];
const STAND = -184, HIPS = [0, 0, 0];

// fly0: a frame of her flight, where the body is straight; stood: one with the feet on the ground
export function actor(M, fly0, stood) {
  const NARROW = 4, fly = { r: fly0.r, l: fly0.l.map((x) => x.slice()) };
  const W0 = A.world(M, fly.r, fly.l), F0 = A.world(M, stood.r, stood.l), up = X(-10), rest = {};
  for (let b = 1; b < M.n; b++) rest[b] = b === 1 ? W0[1].M : mul(b === 3 ? X(-15) : up, W0[b].M);
  // the thighs closer to each other, right from the hips
  const inner = LEGS.map((L, i) => A.ap(A.tr(rest[1]), [-SIDE[i] * NARROW, 0, 0]));
  LEGS.forEach((L, i) => { fly.l[L[0]] = add(fly.l[L[0]], inner[i]).map((x) => Math.round(x + 1e-6)); });
  const far = (b) => unit(M.V[b].reduce((a, p) => len(p) > len(a) ? p : a, [0, 0, 1])), out = (s, v) => [v[0] * s, v[1], v[2]];
  const arm0 = ARMS.map((L) => { const P = M.V[L.at(-1)], m = P.reduce((a, p) => add(a, p), [0, 0, 0]).map((x) => x / P.length), T = rest[L[0]]; return { u: unit(A.ap(T, fly.l[L[1]])), g: unit(A.ap(rest[L[1]], add(fly.l[L.at(-1)], A.ap(A.rot(fly.r[L.at(-1)]), m)))) }; });
  // the legs, by where the front of each piece looks
  const leg0 = LEGS.map(([t, s, f], i) => {
    const front = (m) => [-m[2], -m[5], -m[8]], one = (b, l) => { const d = unit(A.ap(rest[b], l)); return A.mul(A.tr(basis(d, front(rest[b]))), rest[b]); };
    const toe = M.V[f].map((p) => A.ap(F0[f].M, p)).filter((p) => p[1] > 40).reduce((a, p) => Math.hypot(p[0], p[2]) > Math.hypot(a[0], a[2]) ? p : a, [0, 0, 0]);
    return { t: one(t, fly.l[s]), s: one(s, fly.l[f]), long: [len(fly.l[s]), len(fly.l[f])], foot: F0[f].M, head: Math.atan2(toe[0], -toe[2]) / D };
  });
  const home = { b: HIPS, r: HIPS, c: HIPS, h: HIPS, w: [0, 0, 0], s: [26, 82], d: [1] };
  for (const n of "LR") Object.assign(home, { [n + "u"]: [0.42, 0.9, 0.08], [n + "g"]: [0.24, 0.94, -0.24], [n + "t"]: [0], [n + "e"]: [0], [n + "f"]: [25, -59, n === "L" ? 2 : 14], [n + "a"]: [0], [n + "p"]: [0], [n + "o"]: [16], [n + "k"]: [0.2, 0] });

  const tracks = (keys) => {
    const t = {};
    for (const f of Object.keys(keys).map(Number).sort((a, b) => a - b)) for (const [k, v] of Object.entries(keys[f] === "rest" ? home : keys[f])) for (const n of k in home ? [k] : ["L" + k, "R" + k]) {
      const T = t[n] = t[n] || [];
      if (T.length && T.at(-1)[0] === f) T.pop();
      T.push([f, v === "rest" ? home[n] : [].concat(v)]);
    }
    return t;
  };
  // lifts what hangs until nothing is below the ground: always the same way, so that it does not jump from one frame to the next
  const lift = (R, at, b, floor) => {
    const low = (m) => { let y = -1e9; for (const p of M.V[b]) y = Math.max(y, m[3] * p[0] + m[4] * p[1] + m[5] * p[2] + at[1]); return y; };
    if (low(R) <= floor) return R;
    const d = A.ap(R, far(b)), ax = unit(cross(d, [0, -1, 0.25 * Math.max(0, d[1])]));
    let a = 0, z = 0, best = [1e9, 0];
    for (z = 6; z < 150; z += 6) { const y = low(A.mul(spin(ax, z), R)); if (y <= floor) break; if (y < best[0]) best = [y, z]; a = z; }
    if (z >= 150) return A.mul(spin(ax, best[1]), R);
    for (let i = 0; i < 9; i++) { const m = (a + z) / 2; if (low(A.mul(spin(ax, m), R)) > floor) a = m; else z = m; }
    return A.mul(spin(ax, z), R);
  };
  // half `k` of a ribbon or of the hair in the direction `to`, or as low as the ground allows
  const flat = (R0, b, k, to, at, bias = 0.3, top = -0.45) => {
    const [x, y] = to, z = to[2] + bias, h = Math.hypot(x, z) || 1, d0 = A.ap(R0, k ? far(b) : unit(fly.l[b + 1])), aim = (y) => { const g = Math.sqrt(1 - y * y) / h; return A.mul(align(d0, [x * g, y, z * g]), R0); };
    let e = Math.max(-0.95, Math.min(0.95, y)), R = aim(e);
    for (let n = 0; n < 45 && e > top && Math.max(...M.V[b].map((p) => A.ap(R, p)[1])) + at[1] > (k ? -1 : -9); n++) R = aim(e -= 0.03);
    return R;
  };
  // the forearm goes up as much as it takes to have the hand above the ground
  const above = (W, C, L, i, u, g, floor) => {
    if (!floor) return g;
    const a = align(arm0[i].u, u), S = add(A.ap(W[2].M, fly.l[L[0]]), W[2].t), E = add(A.ap(mul(C, a, rest[L[0]]), fly.l[L[1]]), S), w = A.ap(C, g), dir = (k) => A.ap(A.tr(C), unit([w[0], w[1] - k, w[2]]));
    const low = (k) => { const R = mul(C, align(A.ap(a, arm0[i].g), dir(k)), a), H = A.mul(R, rest[L.at(-1)]), t = add(A.ap(A.mul(R, rest[L[1]]), fly.l[L.at(-1)]), E); return Math.max(...M.V[L.at(-1)].map((p) => A.ap(H, p)[1] + t[1])); };
    if (low(0) <= 2) return g;
    let p = 0, q = 3;
    for (let n = 0; n < 10; n++) { const k = (p + q) / 2; if (low(k) > 2) p = k; else q = k; }
    return dir(q);
  };
  const put = (o, f, W, b, R) => { const P = W[M.par[b]]; o.r[f][b] = A.angles(A.mul(A.tr(P.M), R), f > 1 ? o.r[f - 1][b] : fly.r[b], 1e-6); W[b] = { M: R, t: add(A.ap(P.M, o.l[f][b]), P.t) }; };
  // the two pieces of a leg, from the hips to the ankle
  const step = (o, f, W, i, ankle, pole, foot) => {
    const [t, s, q] = LEGS[i], g = leg0[i], [a, b] = g.long, S = add(A.ap(W[1].M, o.l[f][t]), W[1].t), d = sub(ankle, S), n = Math.max(30, Math.min(a + b - 0.5, len(d))), x = unit(d);
    const y = unit(sub(pole, x.map((v) => v * dot(x, pole)))), c = (a * a + n * n - b * b) / (2 * a * n), h = Math.sqrt(Math.max(0, 1 - c * c));
    const u = x.map((v, j) => v * c + y[j] * h), v = unit(x.map((v, j) => v * n - u[j] * a));
    put(o, f, W, t, A.mul(basis(u, y), g.t)); put(o, f, W, s, A.mul(basis(v, y), g.s)); put(o, f, W, q, foot);
  };

  // `root`: place of the Digimon in each frame, when it moves; `floor`: false for what happens in the air
  function act({ N, loops = [], sounds = [], root = null, floor = true, breath = 1, flap = null, from = null }, keys) {
    const t = tracks(keys), o = { N, loops, sounds, tex: [], r: [], l: [] }, loop = loops.find((p) => p.c === 255), whole = loop && loop.s === 1 && loop.e === N ? [1, N] : null;
    for (let f = 1; f <= N; f++) {
      const v = (k) => t[k] ? track(t[k], f, whole) : home[k];
      o.r[f] = fly.r.map((x) => x.slice()); o.l[f] = fly.l.map((x) => x.slice()); o.r[f][0] = [0, 0, 0]; o.l[f][0] = root ? root(f).map((x) => Math.round(x + 1e-6)) : [0, 0, 0];
      const W = [{ M: [1, 0, 0, 0, 1, 0, 0, 0, 1], t: [0, 0, 0] }];
      // she breathes: once in each turn of a cycle, and in the others only away from the ends
      const T = whole ? N - 1 : loop ? loop.e - loop.s : 40, f0 = loop ? loop.s : 1, calm = (loop ? 1 : Math.min(1, (f - 1) / 8, (N - f) / 8)) * (loop && !whole && (f < loop.s || f > loop.e) ? 0 : 1), air = breath * calm * Math.sin(2 * Math.PI * (f - f0) / T), turns = loop ? Math.max(1, Math.round(T / 24)) : T / 24;
      const beat = flap || ((x) => [0, 11 * calm * Math.sin(2 * Math.PI * (x - f0) * turns / T), 0]), his = from && from(f);
      const r = v("r"), c = add(v("c"), [-1.6 * air, 0, 0]), b = v("b"), H = his ? his.H : turn(r), C = his ? A.mul(his.C, X(-1.6 * air)) : A.mul(H, turn(c)), yaw = his ? his.yaw : r[1];
      o.l[f][1] = (his && his.legs ? sub(his.hip, A.ap(A.mul(H, rest[1]), add(fly.l[LEGS[0][0]], fly.l[LEGS[1][0]]).map((x) => x / 2))) : [b[0], STAND + b[1], b[2]]).map((x) => Math.round(x + 1e-6));
      put(o, f, W, 1, A.mul(H, rest[1])); put(o, f, W, 2, A.mul(C, rest[2]));
      put(o, f, W, 3, his ? A.mul(his.head, rest[3]) : mul(C, turn(add(v("h"), [1.2 * air, 0, 0])), rest[3]));
      if (his && floor) {        // her head is bigger here than in World 2: on the ground it comes forward
        const tilt = (a) => { put(o, f, W, 3, mul(C, X(a), A.tr(C), his.head, rest[3])); return Math.max(...M.V[3].map((q) => A.ap(W[3].M, q)[1])) + W[3].t[1]; };
        if (tilt(0) > 4) { let p = 0, q = 45; for (let n = 0; n < 8; n++) { const a = (p + q) / 2; if (tilt(a) > 4) p = a; else q = a; } tilt(q); }
      }
      // the hair hangs straight down behind the back, and lies on it when she bends: never through it
      const g = v("d")[0], fwd = A.ap(A.tr(Y(yaw)), A.ap(C, [0, -1, 0])), lean = Math.atan2(-fwd[2], Math.max(-fwd[1], 1e-6 - 1)) / D, hang = mul(Y(yaw + (his ? 0 : c[1] * 0.8)), X(Math.max(lean, 0) + 3), Z(his ? 0 : r[2] * 0.5));
      for (const b of [4, 5]) {
        const free = A.mul(hang, rest[b]), tied = mul(C, X(3), rest[b]);
        put(o, f, W, b, his && his.hair ? A.mul(his.hair[b - 4], rest[b]) : g >= 1 ? free : g <= 0 ? tied : mix(tied, free, g));
        if (floor && !(his && his.hair)) put(o, f, W, b, lift(W[b].M, W[b].t, b, -2));
        else if (floor) { const R = W[b].M, sits = Math.max(0, Math.min(1, (A.ap(C, [0, -1, 0])[1] * -1 - 0.02) / 0.14)), d = A.ap(R, b === 4 ? unit(fly.l[5]) : far(5)); if (Math.max(...M.V[b].map((q) => A.ap(R, q)[1])) + W[b].t[1] > (b === 4 ? -9 : -1)) put(o, f, W, b, mix(flat(R, b, b - 4, d, W[b].t, 0, Math.min(d[1], b === 4 ? 0.12 : 0)), R, sits)); }       // under the back, never through it
      }
      ARMS.forEach((L, i) => {
        const n = "LR"[i], u = his ? his.arms[i][0] : unit(out(SIDE[i], v(n + "u"))), d = above(W, C, L, i, u, his ? his.arms[i][1] : unit(out(SIDE[i], v(n + "g"))), floor), a = align(arm0[i].u, u), e = align(A.ap(a, arm0[i].g), d), hand = mul(C, spin(d, SIDE[i] * v(n + "t")[0]), e, a), y = v(n + "e")[0];
        put(o, f, W, L[0], mul(C, a, rest[L[0]]));
        for (const b of L.slice(1)) put(o, f, W, b, A.mul(hand, rest[b]));
        if (y) put(o, f, W, L.at(-1), mul(C, spin([1, 0, 0], -y), A.tr(C), W[L.at(-1)].M));
      });
      const back0 = Y(yaw);
      WINGS.forEach((L, i) => L.forEach((b, k) => {
        const s = SIDE[i], [raise, back, apart] = add(v("w"), beat(f - 0.9 * k)), R = mul(C, Y(-s * back), Z(-s * (raise * (1 - 0.1 * k) + 0.6 * air + apart * (1.5 - k))), rest[b]);
        put(o, f, W, b, R);
        if (floor) put(o, f, W, b, lift(R, W[b].t, b, -3));
      }));
      const sw = v("s");
      RIBBONS.forEach((L, i) => L.forEach((b, k) => {
        let R = mul(his ? H : back0, X(sw[k] + 3 * air), k ? X(-46) : X(-33), rest[b]);
        if (his) {      // as in World 2, and flat on the ground when there is no room below
          R = flat(R, b, k, his.ribbons[i][k], add(A.ap(W[M.par[b]].M, o.l[f][b]), W[M.par[b]].t));
        }
        put(o, f, W, b, R);
        if (floor && !his) put(o, f, W, b, lift(R, W[b].t, b, k ? -1 : -9));
      }));
      if (his && his.legs) LEGS.forEach((L, i) => {
        const q = his.legs[i], foot = mul(q.M, Y(leg0[i].head), leg0[i].foot), at = q.at.slice(), low = Math.max(...M.V[L[2]].map((p) => A.ap(foot, p)[1])) + at[1];
        if (floor && low > 2) at[1] -= low - 2;
        step(o, f, W, i, at, q.pole, foot);
      });
      else LEGS.forEach((_, i) => {
        const n = "LR"[i], s = SIDE[i], k = v(n + "k"), y = Y(r[1]);
        const at = A.ap(y, out(s, v(n + "f"))), foot = mul(y, Y(leg0[i].head - s * v(n + "o")[0]), turnFoot(leg0[i].head, v(n + "a")[0]), leg0[i].foot), low = Math.max(...M.V[LEGS[i][2]].map((p) => A.ap(foot, p)[1])) + at[1];
        if (floor && low > 2) at[1] -= low - 2;
        step(o, f, W, i, at, A.ap(y, unit([s * k[0], k[1], -1])), foot);
        const follow = v(n + "p")[0], [, shin, boot] = LEGS[i];
        if (follow) put(o, f, W, boot, mix(foot, mul(align([0, 1, 0], unit(sub(W[boot].t, W[shin].t))), foot), follow));
      });
    }
    for (const p of loops) if (p.e <= N) for (let b = 1; b < M.n; b++) { o.r[p.e][b] = o.r[p.s][b].slice(); o.l[p.e][b] = o.l[p.s][b].slice(); }
    return o;
  }
  // the toes go down around the ankle, across the foot
  const turnFoot = (head, a) => mul(Y(-head), X(a), Y(head));
  const mix = (p, q, k) => { const a = A.quat(A.angles(p, [0, 0, 0], 1e-6)); let b = A.quat(A.angles(q, [0, 0, 0], 1e-6)); if (a.reduce((s, x, i) => s + x * b[i], 0) < 0) b = b.map((x) => -x); const m = a.map((x, i) => x + (b[i] - x) * k), l = Math.hypot(...m); return A.qm(m.map((x) => x / l)); };

  // An animation that she brings from her disc or from another: the feet `wide` units further apart, and each knee ahead of its foot.
  // `sway`: degrees that the wings go forward and back, on top of what they do
  function knees(c, wide, sway = 0) {
    const o = { ...c, bytes: undefined, r: c.r.map((f) => f && f.map((x) => x.slice())), l: c.l.map((f) => f && f.map((x) => x.slice())) };
    for (let f = 1; f <= c.N; f++) {
      LEGS.forEach((L, i) => { o.l[f][L[0]] = add(o.l[f][L[0]], inner[i]).map((x) => Math.round(x + 1e-6)); });
      const W = A.world(M, o.r[f], o.l[f]), H = A.mul(W[1].M, A.tr(rest[1])), side = A.ap(H, [1, 0, 0]);
      LEGS.forEach((L, i) => { const s = SIDE[i], foot = W[L[2]].M, at = add(W[L[2]].t, side.map((x) => x * s * wide)); step(o, f, W, i, at, A.ap(H, unit([s * 0.2, 0, -1])), foot); });
      const C = A.mul(W[2].M, A.tr(rest[2])), a = sway * Math.min(1, (f - 1) / 6, (c.N - f) / 6);
      if (sway) WINGS.forEach((L, i) => L.forEach((b, j) => put(o, f, W, b, mul(C, Y(-SIDE[i] * a * Math.sin(2 * Math.PI * (f - 1 - 0.9 * j) / 20)), A.tr(C), W[b].M))));
    }
    return o;
  }
  // The hair, the wings and the ribbons of a movement of another Digimon: they follow the chest as in the ones above
  function dress(c, hairOnly = false) {
    const o = { ...c, bytes: undefined, r: c.r.map((f) => f && f.map((x) => x.slice())), l: c.l };
    for (let f = 1; f <= c.N; f++) {
      const W = A.world(M, o.r[f], o.l[f]), C = A.mul(W[2].M, A.tr(rest[2])), z = A.ap(C, [0, 0, -1]), y = A.ap(C, [0, -1, 0]), yaw = Math.atan2(-z[0], -z[2]) / D;
      const fwd = A.ap(A.tr(Y(yaw)), y), lean = Math.atan2(-fwd[2], -fwd[1]) / D, k = Math.max(0, Math.min(1, (-y[1] - 0.3) / 0.4)), hang = mul(Y(yaw), X(Math.max(lean, 0) + 3));
      for (const b of [4, 5]) put(o, f, W, b, mix(mul(C, X(3), rest[b]), A.mul(hang, rest[b]), k * k * (3 - 2 * k)));
      if (hairOnly) continue;
      WINGS.forEach((L, i) => L.forEach((b, j) => put(o, f, W, b, mul(C, Y(-SIDE[i] * 14 * Math.min(1, (f - 1) / 6, (c.N - f) / 6) * Math.sin(2 * Math.PI * (f - 1 - 0.9 * j) / 20)), rest[b]))));
      RIBBONS.forEach((L) => L.forEach((b, i) => put(o, f, W, b, mix(mul(C, X(i ? 6 : -4), rest[b]), mul(Y(yaw), X(i ? 30 : -4), rest[b]), k))));
      for (const b of [4, 5, ...WINGS.flat(), ...RIBBONS.flat()]) put(o, f, W, b, mix(W[b].M, lift(W[b].M, W[b].t, b, b === 21 || b === 23 ? -9 : -1), k));       // upside down in a kick, it is too fast to turn them
    }
    return o;
  }
  // Her own movements of World 2, where she has the same pieces: gives act the pose of the frame `at(f)` of a clip. The legs too, or
  // only the body above the hips
  function world2(w, id, at, legs = true) {
    const clip = w.clips.find((c) => c.id === id), K = 0.1985, W00 = pose(w, w.clips.find((c) => c.id === 0).trs, 0), mid = (W) => add(W[25].t, W[28].t).map((x) => x / 2), z0 = mid(W00), place = (p) => [(p[0] - z0[0]) * K, p[1] * K + 5, (p[2] - z0[2]) * K];
    const middle = (b) => { const P = w.tris.filter((t) => t.b === b).flatMap((t) => t.p); return P.reduce((a, p) => add(a, p), [0, 0, 0]).map((x) => x / P.length); }, hand = [6, 9].map(middle), tip = [20, 23].map(middle);
    const frame = (n) => {
      const W = pose(w, clip.trs, n), m = (b) => W[b].R, up = (b) => A.ap(A.tr(m(0)), b), H = legs ? m(24) : turn(HIPS), level = Math.hypot(H[2], H[8]) > 0.5;
      return {
        H, C: m(0), head: m(1), hair: legs && [m(2), m(3)], yaw: level ? Math.atan2(H[2], H[8]) / D : 0, hip: place(mid(W)),
        arms: [[4, 5, 6], [7, 8, 9]].map(([s, e, h], i) => { const E = W[e].t.map(Number), c = add(A.ap(m(h), hand[i]), W[h].t); return [unit(up(sub(E, W[s].t))), unit(up(sub(c, E)))]; }),
        ribbons: [[18, 19, 20], [21, 22, 23]].map(([a, c, e], i) => [unit(sub(W[c].t, W[a].t)), unit(sub(add(A.ap(m(e), tip[i]), W[e].t), W[c].t))]),
        legs: legs && [[25, 26, 27], [28, 29, 30]].map(([t, s, q]) => { const T = place(W[t].t), S = place(W[s].t), Q = place(W[q].t), x = unit(sub(Q, T)), e = sub(S, T), k = dot(e, x), F = m(q); return { M: F, at: Q, pole: add(unit(sub(e, x.map((v) => v * k))), A.ap(F, [0, 0, -0.4])) }; })
      };
    };
    const seen = {};
    return (f) => { const n = Math.max(0, Math.min(clip.n - 1, Math.round(at(f)))); return seen[n] = seen[n] || frame(n); };
  }
  // the feathers and the ribbons of a movement, above the ground
  function rise(c) {
    const o = { ...c, r: c.r.map((f) => f && f.map((x) => x.slice())) };
    for (let f = 1; f <= c.N; f++) { const W = A.world(M, o.r[f], o.l[f]); for (const b of WINGS.flat()) put(o, f, W, b, lift(W[b].M, W[b].t, b, -2)); for (const L of RIBBONS) L.forEach((b, k) => put(o, f, W, b, flat(W[b].M, b, k, A.ap(W[b].M, k ? far(b) : unit(fly.l[b + 1])), add(A.ap(W[M.par[b]].M, o.l[f][b]), W[M.par[b]].t)))); }
    return o;
  }
  // from one movement to another, between two frames
  function fuse(a, b, f0, f1) {
    const o = { ...a, r: [], l: [] };
    for (let f = 1; f <= a.N; f++) {
      const x = Math.max(0, Math.min(1, (f - f0) / (f1 - f0))), k = x * x * (3 - 2 * x);
      o.r[f] = a.r[f].map((r, j) => k <= 0 && f === 1 ? r.slice() : A.angles(k <= 0 ? A.rot(r) : k >= 1 ? A.rot(b.r[f][j]) : mix(A.rot(r), A.rot(b.r[f][j]), k), o.r[f - 1] ? o.r[f - 1][j] : r, 1e-6));
      o.l[f] = a.l[f].map((l, j) => l.map((y, q) => Math.round(y + (b.l[f][j][q] - y) * k + 1e-6)));
    }
    return o;
  }
  // both feet stay where they are in the pose `ref`, and the hips over them
  function plant(c, ref) {
    const o = { ...c, bytes: undefined, r: c.r.map((f) => f && f.map((x) => x.slice())), l: c.l.map((f) => f && f.map((x) => x.slice())) }, Q = A.world(M, ref.r, ref.l);
    for (let f = 1; f <= c.N; f++) {
      o.l[f][1] = ref.l[1].slice();
      for (const L of LEGS) o.l[f][L[0]] = ref.l[L[0]].slice();
      const W = A.world(M, o.r[f], o.l[f]);
      LEGS.forEach((L, i) => { const e = sub(Q[L[1]].t, add(Q[L[0]].t, Q[L[2]].t).map((x) => x / 2)); step(o, f, W, i, Q[L[2]].t, add(unit(e), A.ap(Q[L[2]].M, [0, 0, 0])), Q[L[2]].M); });
    }
    return o;
  }
  // The legs of the sleep: side by side while she stretches; then the right one goes up on its own side, passes ahead of the left
  // knee and comes down on it. Places of the knee and the ankle, seen from between the hips and as she is turned
  const SIT = [
    { k: [[1, [16, 58, -14]], [27, [16, 58, -16]], [34, [14, 25, -52]]], a: [[1, [15, 120, 0]], [27, [15, 119, -4]], [34, [13, 86, -46]]], toes: [[1, [22, 4]], [34, [24, 0]]] },
    { k: [[1, [-16, 58, -14]], [27, [-16, 58, -16]], [33, [-24, -8, -54]], [38, [-14, -30, -50]], [43, [-1, -20, -54]]], a: [[1, [-15, 120, 4]], [27, [-15, 118, 0]], [30, [-24, 90, -44]], [33, [-30, 34, -92]], [38, [0, 6, -98]], [43, [33, 30, -74]]], toes: [[1, [30, 4]], [30, [30, 10]], [43, [34, 30]]] }];
  function sit(c) {
    const o = { ...c, bytes: undefined, r: c.r.map((f) => f && f.map((x) => x.slice())), l: c.l.map((f) => f && f.map((x) => x.slice())) };
    for (let f = 1; f <= c.N; f++) {
      const W = A.world(M, o.r[f], o.l[f]), H = A.mul(W[1].M, A.tr(rest[1])), yaw = Y(Math.atan2(H[2], H[8]) / D), mid = add(W[25].t, W[28].t).map((v) => v / 2);
      SIT.forEach((q, i) => {
        const L = LEGS[i], at = add(mid, A.ap(yaw, track(q.a, f))), [toe, out] = track(q.toes, f), pole = sub(add(mid, A.ap(yaw, track(q.k, f))), W[L[0]].t);
        step(o, f, W, i, at, pole, W[L[2]].M);
        const shin = unit(sub(W[L[2]].t, W[L[1]].t));
        put(o, f, W, L[2], mul(align([0, 1, 0], shin), yaw, Y(leg0[i].head + (i ? out : -out)), turnFoot(leg0[i].head, toe), leg0[i].foot));
      });
      // higher in the air, for the foot that hangs not to go into the ground
      o.l[f][1][1] -= Math.round(Math.max(0, Math.max(...LEGS.flatMap((L) => M.V[L[2]].map((q) => A.ap(W[L[2]].M, q)[1] + W[L[2]].t[1]))) + 4) + 1e-6);
    }
    return o;
  }
  return { act, knees, dress, home, plant, sit, world2, fuse, rise };
}

const wave = (N, top, bottom, late = 0) => (f) => { const x = 2 * Math.PI * (f - 1) / (N - 1) - late, k = Math.sin(x) + 0.18 * Math.sin(2 * x); return [4 * Math.cos(x), bottom + (top - bottom) * (k + 1) / 2, 0]; };

// w: herself in World 2; sleep: the movement 9, which comes from Angemon; SHOT: the frame of the shot of the finisher
export function moves(P, G, w, sleep, SHOT) {
  const { act, world2, fuse, rise, plant, sit, dress } = P, out = {}, all = (N) => [{ s: 1, e: N, c: 255 }], snd = (q) => G.clips[q].sounds, REST = "rest";
  // ---- standing: only the breath, with the feet on the same spot
  out[33] = act({ N: 33, loops: all(33), breath: 0, from: world2(w, 0, (f) => (f - 1) * 1.5) }, {});          // ready to fight, as in World 2
  const ready = { ...out[33], r: [], l: [] }, stays = (N) => { const o = { ...ready, N, r: [], l: [] }; for (let f = 1; f <= N; f++) { o.r[f] = out[33].r[1]; o.l[f] = out[33].l[1].map((x) => x.slice()); } return o; };

  // ---- tired, ill, hungry: bent forward, the wings down, the arms hanging
  const weak = { b: [0, 9, 4], c: [20, 0, 0], h: [16, 0, 0], w: [-13, 16, -5], u: [0.3, 0.93, -0.16], g: [0.14, 0.94, -0.3] }, sigh = (o = {}) => ({ 1: { ...weak, ...o }, 17: { ...weak, ...o, c: [24, 0, 0], h: [18, 0, 0], w: [-17, 18, -5], b: [0, 11, 4] } });
  for (const q of [18, 34]) out[q] = act({ N: 33, loops: all(33), sounds: snd(q), breath: 0.4 }, sigh(q === 18 ? { c: [26, 0, 0], h: [20, 0, 0] } : {}));
  const belly = { u: [0.62, 0.77, -0.12], g: [-0.7, 0.24, -0.67] };
  out[14] = act({ N: 33, loops: all(33), sounds: snd(14), breath: 0.4 }, sigh({ Lu: belly.u, Lg: belly.g }));
  out[15] = act({ N: 33, loops: all(33), sounds: snd(15), breath: 0.4 }, sigh(belly));
  const hold = { u: [0.4, 0.88, -0.26], g: [-0.42, 0.72, -0.56], c: [16, 0, 0], h: [8, 0, 0] };
  out[16] = act({ N: 33, loops: all(33), sounds: snd(16), breath: 0 }, { 1: { ...weak, ...hold, r: [0, 0, 0] }, 9: { r: [0, 5, 2], b: [3, 14, 4] }, 17: { r: [0, 0, 0], b: [0, 9, 4] }, 25: { r: [0, -5, -2], b: [-3, 14, 4] } });
  out[17] = act({ N: 41, loops: all(41), sounds: snd(17), breath: 0.4 }, { 1: { ...weak, c: [12, 0, 0], h: [14, 0, 4] }, 24: { c: [18, 0, 0], h: [34, 0, 8] }, 28: { h: [12, 0, 2] }, 34: { h: [14, 0, 4] } });
  out[19] = act({ N: 47, loops: [{ s: 9, e: 41, c: 255 }], sounds: snd(19), breath: 0.6 }, { 1: REST, 9: { ...weak, c: [14, 0, 0], h: [24, 0, 0], u: [0.4, 0.9, -0.16], g: [-0.32, 0.8, -0.5] }, 41: { ...weak, c: [14, 0, 0], h: [24, 0, 0], u: [0.4, 0.9, -0.16], g: [-0.32, 0.8, -0.5] }, 47: REST });

  // ---- she does not walk: she flies. Tired, with a slower beat, the head low and the body bent; to run, a faster one
  const flight = (N, speed, high, o, top, bottom, lift) => act({ N, loops: all(N), floor: true, breath: 0, flap: wave(N, top, bottom), root: (f) => [0, 0, speed * (f - 1)] }, Object.fromEntries([0, 1, 2, 3].map((i) => {
    const f = 1 + i * (N - 1) / 4, y = -high + [0, lift, 0, -lift][i];
    return [f, { u: [0.45, 0.86, 0.12], g: [0.3, 0.88, -0.1], k: [0.25, 0], o: 10, w: [0, 0, 0], ...o, b: [0, y, 0], Lf: [22, y - 82, 40 + o.r[0]], Rf: [22, y - 70, 24 + o.r[0]], La: 48, Ra: 38, s: [30 + 5 * Math.sin(i * Math.PI / 2 - 1), 42 + 9 * Math.sin(i * Math.PI / 2 - 1.8)] }];
  })));
  const cruise = { r: [12, 0, 0], c: [2, 0, 0], h: [-10, 0, 0] };
  for (const q of [2, 35]) out[q] = flight(23, -31, 96, cruise, 36, -30, 6);
  for (const q of [4, 36]) out[q] = flight(17, -50, 96, { ...cruise, r: [22, 0, 0], h: [-18, 0, 0], u: [0.4, 0.8, 0.4], g: [0.26, 0.86, 0.3] }, 38, -32, 6);
  out[3] = flight(37, -22, 84, { r: [14, 0, 0], c: [18, 0, 0], h: [22, 0, 0], u: [0.3, 0.94, -0.1], g: [0.14, 0.95, -0.24], w: [-14, 0, -4] }, 32, -20, 7);

  // ---- standing she stays in the air, low: the body straight, the toes down, one foot behind the other, the arms open and the wings
  // slow. Tired, the head and the arms hang and she is lower
  const hover = (N, high, o, top, bottom) => act({ N, loops: all(N), floor: true, breath: 0, flap: wave(N, top, bottom) }, Object.fromEntries([0, 1, 2, 3].map((i) => {
    const y = -high + [0, 5, 0, -5][i], late = [2, 0, -2, 0][i];
    return [1 + i * (N - 1) / 4, { k: [0.12, 0], o: 6, w: [0, 0, 0], ...o, b: [0, y, 0], Rf: [17, y - 60 + late, 2], Lf: [18, y - 68 + late, 18 + late], Ra: 52, La: 58, s: [10 + 5 * Math.sin(i * Math.PI / 2 - 1), 16 + 9 * Math.sin(i * Math.PI / 2 - 1.8)] }];
  })));
  out[0] = hover(43, 58, { r: [2, 0, 0], c: [-2, 0, 0], h: [2, 0, 0], u: [0.62, 0.77, -0.06], g: [0.66, 0.68, -0.32] }, 16, -12);
  out[1] = hover(33, 44, { r: [6, 0, 0], c: [12, 0, 0], h: [20, 0, 8], u: [0.3, 0.94, -0.16], g: [0.1, 0.95, -0.28], w: [-10, 0, -4] }, 10, -12);

  // ---- happy: laughs with the hand in front of her mouth, as in World 2
  const laugh = world2(w, 80, (f) => f <= 9 ? (f - 1) * 2.4 : f <= 23 ? 20 + (f - 9) * 1.4 : 40, false);
  out[5] = fuse(act({ N: 31, breath: 0 }, { 1: REST }), act({ N: 31, loops: [{ s: 9, e: 23, c: 255 }], breath: 0, from: laugh }, { 1: { w: [5, 0, 2] }, 9: { b: [0, 0, 0] }, 12: { b: [0, 5, 0] }, 16: { b: [0, 0, 0] }, 19: { b: [0, 5, 0] }, 23: { b: [0, 0, 0] } }), 1, 7);
  out[5] = { ...fuse(out[5], act({ N: 31, breath: 0 }, { 1: REST }), 23, 31), loops: [{ s: 9, e: 23, c: 5 }], sounds: snd(5) };
  // ---- displeased: arms crossed, turns the face away
  const folded = { Lu: [0.52, 0.8, -0.3], Lg: [-0.8, -0.02, -0.6], Ru: [0.52, 0.74, -0.42], Rg: [-0.74, 0.16, -0.66] };
  out[7] = act({ N: 51, sounds: snd(7) }, { 1: REST, 9: { ...folded, h: [4, 0, 0] }, 16: { ...folded, h: [-8, 44, 0], c: [-4, 8, 0], w: [-6, 6, 0] }, 38: { ...folded, h: [-8, 44, 0], c: [-4, 8, 0], w: [-6, 6, 0] }, 42: { ...folded, h: [2, 10, 0] }, 51: REST });
  // ---- eating: takes the food at frame 11 and carries it to the mouth
  const held = { Ru: [0.5, 0.6, -0.62], Rg: [-0.42, -0.72, -0.5] }, bite = { h: [16, 0, 0] }, chew = { h: [3, 0, 4] };
  out[8] = act({ N: 51, sounds: snd(8) }, { 1: REST, 11: { Ru: [0.24, 0.5, -0.83], Rg: [0, -0.05, -1], c: [14, 0, 0], h: [2, 0, 0] }, 20: { ...held, c: [2, 0, 0], h: [2, 0, 0] }, 26: chew, 29: bite, 32: chew, 35: { h: [4, 0, -4] }, 38: chew, 41: { ...held, ...bite }, 44: { ...held, ...chew, c: [2, 0, 0] }, 51: REST });

  // ---- on the ground
  const kneel = { b: [0, 92, 6], r: [6, 0, 0], c: [10, 0, 0], h: [6, 0, 0], f: [27, -24, 74], a: 78, k: [0.3, 0.8], o: 4, s: [70, 88], w: [6, 10, 0] };
  const crouch = { b: [0, 70, 10], r: [30, 0, 0], c: [22, 0, 0], h: [-20, 0, 0], Lf: [31, -59, -14], Rf: [30, -46, 34], La: 0, Ra: 40, k: [0.4, 0.1], o: 14, u: [0.4, 0.82, -0.4], g: [0.1, 0.96, -0.26], w: [10, 14, 0], s: [60, 88] };
  const fours = { b: [0, 100, 26], r: [58, 0, 0], c: [12, 0, 0], h: [-30, 0, 0], f: [27, -20, 92], a: 84, k: [0.3, 0.9], o: 0, u: [0.34, 0.5, -0.8], g: [0.1, 0.55, -0.83], w: [26, 34, 0], s: [84, 88] };
  const prone = { b: [0, 158, 0], r: [90, 0, 0], c: [-16, 0, 0], h: [-12, 0, 0], f: [24, -22, 119], a: 88, k: [0.15, 1], o: 0, u: [0.75, -0.62, -0.2], g: [-0.62, -0.75, -0.2], w: [10, 34, 6], s: [88, 90], d: 0 };

  // asleep: sits in the air with a leg over the other, the chin on the hand, as Angemon
  out[9] = fuse(act({ N: sleep.N, breath: 0 }, { 1: REST }), rise(dress(sit(sleep), true)), 1, 9);
  Object.assign(out[9], { loops: sleep.loops, sounds: sleep.sounds });
  out[21] = act({ N: 45, sounds: snd(21) }, { 1: prone, 5: prone, 17: { ...fours, d: 0.4 }, 26: { ...kneel, u: [0.36, 0.86, -0.36], g: [0.1, 0.86, -0.5], d: 1 }, 34: { ...crouch, d: 1 }, 45: REST });
  // ---- in the toilet: squats with the knees apart, the fists ahead, trembling with the effort
  const squat = (y) => ({ b: [0, 66 + y, 26], r: [12, 0, 0], c: [20, 0, 0], h: [4 + y, 0, 0], f: [36, -59, -4], k: [0.55, 0], o: 26, u: [0.6, 0.7, -0.4], g: [-0.16, -0.34, -0.93], w: [4, 14, 0], s: [62, 88] });
  out[10] = act({ N: 51, sounds: snd(10), breath: 0 }, { 1: REST, 10: squat(0), 15: squat(3), 17: squat(0), 21: squat(3), 23: squat(0), 27: squat(4), 29: squat(0), 34: squat(0), 41: squat(0), 51: REST });
  // ---- celebrates: crosses the arms and gathers, shoots up with a fist ahead, turns once with the arms open and stops up there with
  // the chest out; the hands come together on the chest while the wings bring her down
  const air = (y, o) => ({ b: [0, -y, 0], Lf: [20, -68 - y, 26], Rf: [20, -92 - y, 58], La: 46, Ra: 54, k: [0.2, 0], o: 6, s: [30, 40], ...o });
  const open = { u: [0.93, -0.2, 0.1], g: [0.86, -0.46, -0.1], c: [-12, 0, 0], h: [-12, 0, 0] }, heart = { u: [0.52, 0.72, -0.46], g: [-0.66, -0.34, -0.66] };
  out[11] = act({ N: 61, sounds: snd(11), breath: 0, flap: (f) => [0, 0, 0] }, {
    1: { ...P.home, r: [0, 0, 0] }, 7: { b: [0, 42, 10], r: [8, 0, 0], c: [22, 0, 0], h: [-6, 0, 0], ...heart, w: [6, 44, 4], f: REST, a: 0, k: REST, o: REST, s: [50, 84] },
    10: { b: [0, -14, 0], r: [0, 20, 0], c: [2, 0, 0], h: [-16, 0, 0], Lf: [24, -80, 6], Rf: [24, -84, 14], La: 44, Ra: 44, w: [10, -26, 0] },
    14: air(110, { r: [0, 90, 0], Ru: [0.2, -0.97, -0.12], Rg: [0.04, -1, -0.06], Lu: [0.5, 0.84, 0.2], Lg: [0.36, 0.9, 0.2], c: [-6, 0, 0], h: [-22, 0, 0], w: [10, 46, 0] }),
    18: air(160, { r: [0, 215, 0], Ru: [0.72, -0.68, 0], Rg: [0.5, -0.86, -0.1], Lu: [0.8, 0.5, 0.2], Lg: [0.8, 0.4, -0.3], w: [10, -26, 0] }),
    22: air(178, { r: [0, 320, 0], ...open, w: [10, 46, 0] }), 26: air(184, { r: [0, 360, 0], ...open, c: [-16, 0, 0], h: [-18, 0, 0], w: [12, -22, 4] }),
    30: air(176, { ...open, u: [0.8, -0.6, -0.05], g: [0.62, -0.78, -0.1], w: [12, 46, 4] }), 34: air(180, { ...open, c: [-14, 0, 0], h: [-16, 0, 0], w: [12, -22, 4] }), 38: air(168, { ...open, u: [0.8, 0.2, -0.4], g: [0.5, 0, -0.86], w: [10, 46, 0] }),
    43: air(104, { ...heart, c: [4, 0, 0], h: [8, 0, 0], w: [10, -20, 0] }), 48: { b: [0, -20, 0], Lf: [24, -82, 8], Rf: [24, -86, 18], La: 38, Ra: 38, ...heart, h: [8, 0, 0], w: [8, 40, 0] },
    52: { b: [0, 20, 6], f: REST, a: 0, k: REST, o: REST, s: REST, ...heart, c: [10, 0, 0], h: [6, 0, 6], w: [6, -10, 0] }, 61: { ...P.home, r: [0, 360, 0] } });
  // ---- startled, refusing
  const boo = { b: [0, 6, 14], c: [-14, 0, 0], h: [6, 0, 0], u: [0.7, 0.3, -0.62], g: [0.2, -0.78, -0.6], e: 20, w: [34, -8, 6] };
  out[12] = act({ N: 41, sounds: snd(12) }, { 1: REST, 7: boo, 20: boo, 29: { ...boo, c: [-2, 0, 0], u: [0.5, 0.75, -0.42], g: [-0.2, -0.3, -0.93], w: [8, 0, 0] }, 41: REST });
  const no = (x) => ({ Ru: [0.62, 0.5, -0.6], Rg: [x, -0.72, -0.6], Lu: [0.6, 0.8, 0.02], Lg: [-0.52, 0.78, -0.3], h: [2, 60 * (0.1 - x), 0], c: [-3, 0, 0] });
  out[13] = act({ N: 41, sounds: snd(13) }, { 1: REST, 8: no(0.1), 13: no(0.45), 19: no(-0.25), 25: no(0.45), 31: no(0), 41: REST });
  // ---- yes, looks around, up, down, offers the hand
  out[22] = act({ N: 21, sounds: snd(22) }, { 1: { h: [0, 0, 0] }, 6: { h: [22, 0, 0] }, 10: { h: [-2, 0, 0] }, 15: { h: [20, 0, 0] }, 21: { h: [0, 0, 0] } });
  out[23] = act({ N: 41, loops: all(41), sounds: snd(23) }, { 1: { h: [0, 0, 0], c: [0, 0, 0] }, 9: { h: [0, 42, 0], c: [0, 8, 0] }, 17: { h: [0, 42, 0], c: [0, 8, 0] }, 29: { h: [0, -42, 0], c: [0, -8, 0] }, 36: { h: [0, -42, 0], c: [0, -8, 0] } });
  const looks = (q, pose) => act({ N: 39, loops: [{ s: 7, e: 33, c: 255 }], sounds: snd(q) }, { 1: REST, 7: pose, 33: pose, 39: REST });
  out[24] = looks(24, { h: [-36, 0, 0], c: [-8, 0, 0] });
  out[25] = looks(25, { h: [30, 0, 0], c: [10, 0, 0], w: [-10, 12, -4], u: [0.4, 0.9, -0.16], g: [-0.36, 0.78, -0.5] });
  out[29] = looks(29, { Lu: [0.4, 0.62, -0.68], Lg: [0.12, -0.12, -0.98], Lt: 0, h: [6, 0, 0], c: [4, 0, 0] });
  // ---- comes down from a high place, with the wings open
  const h28 = G.clips[28], at28 = (f) => h28.r[f] && Math.max(0, -G.y28[f] - 176), down = {};
  for (let f = 1; f <= h28.N; f++) { const y = Math.max(at28(f), 0), k = Math.min(1, y / 60); down[f] = { b: [0, -y + 22 * Math.max(0, 1 - Math.abs(f - 57) / 4), 0], Lf: [29, -59 - y - 10 * k, 2 + 30 * k], Rf: [29, -59 - y - 20 * k, 14 + 26 * k], La: 42 * k, Ra: 36 * k, w: [12 * k, 34 * Math.sin(f * 0.62) * k, 0], u: [0.42 + 0.4 * k, 0.9 - 0.4 * k, 0.08], s: [26 + 4 * k, 82 - 40 * k] }; }
  out[28] = act({ N: h28.N, sounds: snd(28) }, down);

  // ---- pushes: the hands on the rock, the body straight behind them, and the legs do the work
  const push = {}, T = 16, ahead = 21.25;       // as far in a turn as Angemon; a foot stays where it steps
  const foot = (f, phase) => {
    const x = (f - 1 + phase) % T, on = x < 9, at = (n) => -56 + ahead * n, k = on ? 0 : (x - 9) / 7, z = on ? at(x) : at(9) + (at(0) - at(9)) * k * k * (3 - 2 * k), heel = on ? Math.max(0, (z - 20) / 115) : 1 - k;
    return { z, y: -59 - 26 * heel - (on ? 0 : 20 * Math.sin(Math.PI * k)), a: 34 * heel };
  };
  for (let f = 1; f <= T + 1; f++) { const l = foot(f, 0), r = foot(f, 8); push[f] = { b: [0, 28 + 2 * Math.cos(f * Math.PI / 4), 24], r: [26, 0, 0], c: [2, 0, 0], h: [-14, 0, 0], u: [0.3, 0.2, -0.93], g: [0.02, -0.3, -0.95], e: 66, Lf: [27, l.y, l.z], La: l.a, Rf: [27, r.y, r.z], Ra: r.a, k: [0.25, 0], o: 10, w: [2, 16, 0], s: [50, 86] }; }
  out[27] = act({ N: T + 1, loops: all(T + 1), sounds: snd(27), breath: 0, root: (f) => [0, 0, -ahead * (f - 1)] }, push);

  // ---- defends: the forearms crossed in front of the face and the wings closed around her, from the first frame
  const guard = { b: [0, 20, 8], r: [4, 0, 0], c: [8, 0, 0], h: [12, 0, 0], Lf: [32, -59, -16], Rf: [32, -59, 26], Lu: [0.5, 0.12, -0.86], Lg: [-0.62, -0.72, -0.32], Ru: [0.5, 0.2, -0.84], Rg: [-0.6, -0.7, -0.4], w: [2, -62, -4], k: [0.3, 0] };
  out[37] = act({ N: 11, sounds: snd(37), breath: 0 }, { 1: guard, 3: { ...guard, b: [0, 25, 16], r: [0, 0, 0], w: [2, -48, -4] }, 7: { ...guard, w: [2, -70, -4] }, 11: guard });

  // ---- hit from the front: thrown on her back, sits up, crouches and stands
  const flung = (q, stop) => { const a = G.clips[q], z = a.l[a.N][0][2]; return (f) => { const k = Math.min(1, (f - 1) / (stop - 1)); return [0, 0, z * (1 - (1 - k) ** 2)]; }; };
  const thrown = { b: [0, -10, 0], r: [-46, 0, 0], c: [10, 0, 0], h: [24, 0, 0], f: [30, -116, -86], a: 20, k: [0.3, -0.4], u: [0.7, 0.1, -0.7], g: [0.4, -0.1, -0.9], w: [18, -26, 6], s: [50, 70], d: 1 };
  // on the ground she does not move: the last frame of the fall, and the first one of getting up, are held. The wings beat once she is up
  const down22 = world2(w, 22, (f) => Math.min(10, (f - 6) * 1.5)), up90 = (stand) => world2(w, 90, (f) => (f - stand) * 1.5), later = (stand) => (f) => [0, 11 * Math.max(0, Math.min(1, (f - stand - 6) / 8, (stand + 25 - f) / 6)) * Math.sin((f - stand) * 0.35), 0];



  const falls = (N, stand, a, f0, f1) => fuse(fuse(a, act({ N, breath: 0, flap: () => [0, 0, 0], from: down22 }, {}), f0, f1), act({ N, breath: 0, flap: later(stand), from: up90(stand) }, {}), f1 + 2, f1 + 7);
  out[40] = falls(47, 22, act({ N: 47, breath: 0 }, { 1: { c: [-10, 0, 0], h: [-16, 0, 0], u: [0.7, 0.5, -0.5], g: [0.5, 0.2, -0.84], w: [24, -10, 4], b: [0, 0, 6] }, 6: thrown }), 4, 9);
  const slide = flung(40, 15);
  out[40] = { ...rise(out[40]), sounds: snd(40) };
  for (let f = 1; f <= 47; f++) out[40].l[f][0] = slide(f).map((x) => Math.round(x + 1e-6));
  // ---- hit from behind: falls on her front and rises on her hands and knees
  const struck = { b: [0, 4, 0], r: [44, 0, 0], c: [-14, 0, 0], h: [-24, 0, 0], f: [28, -84, 84], a: 60, k: [0.3, 0.6], u: [0.62, -0.1, -0.78], g: [0.3, -0.2, -0.93], w: [30, 10, 6], s: [50, 60], d: 0.5 };
  out[41] = act({ N: 51, sounds: snd(41), root: flung(41, 14), breath: 0 }, { 1: { c: [-12, 0, 0], h: [-18, 0, 0], u: [0.8, 0.5, 0.2], g: [0.6, 0.4, -0.6], w: [22, 8, 4] }, 6: struck, 11: { ...prone, u: [0.7, -0.6, -0.3], g: [0.1, -0.98, -0.1] }, 24: { ...prone, u: [0.7, -0.6, -0.3], g: [0.1, -0.98, -0.1] }, 32: { ...fours, d: 0.4 }, 38: { ...kneel, u: [0.36, 0.86, -0.36], g: [0.1, 0.86, -0.5], d: 1 }, 43: { ...crouch, d: 1 }, 51: REST });
  out[44] = act({ N: 45, sounds: snd(44), breath: 0, flap: later(18), from: up90(18) }, {});
  out[43] = act({ N: 60, breath: 0, flap: () => [0, 0, 0], from: up90(99) }, {});        // where the fall of her disc ends (angewomon.js)
  // from a blow she goes back to the pose of battle
  const back = (q, f0, f1) => { const o = fuse(out[q], stays(out[q].N), f0, f1); for (let f = 1; f <= o.N; f++) o.l[f][0] = out[q].l[f][0]; return o; };
  out[41] = back(41, 43, 51);

  // ---- technique 1: jumps and turns twice in the air with a leg stretched to the side, which passes in front at frames 11 and 19
  const z46 = G.clips[46], spin46 = (f, y, o) => ({ b: [0, -y, 0], r: [4, 270 + 45 * (f - 11), 14], c: [0, 0, -8], h: [0, 0, -4], Rf: [116, -190 - y, -14], Rk: [0.4, -0.5], Rp: 1, Ra: 38, Ro: 60, Lf: [14, -112 - y, 40], Lk: [0.1, 0], Lp: 0.8, La: 36, Lo: 6, Lu: [0.86, 0.1, -0.3], Lg: [-0.1, -0.3, -0.95], Ru: [0.95, 0.1, 0.2], Rg: [0.9, -0.3, 0.1], w: [8, 24, 0], s: [40, 60], ...o });
  const kick = act({ N: 27, breath: 0, flap: (f) => [0, 12 * Math.sin(f * 0.8), 0], root: (f) => [0, 0, z46.l[f][0][2]] }, {
    1: { ...P.home, b: [0, 4, 0], r: [0, 0, 0] }, 4: { b: [0, 36, 8], r: [12, -34, 0], c: [12, -14, 0], h: [-8, 20, 0], f: REST, a: 0, p: 0, k: REST, o: REST, Lu: [0.3, 0.8, -0.5], Lg: [-0.7, 0.1, -0.7], Ru: [0.7, 0.7, 0.3], Rg: [0.4, 0.6, -0.7], w: [10, 40, 0] },
    6: { ...spin46(6, 30), r: [6, 40, 6], Rf: [60, -120, 0], Lf: [20, -96, 20] }, 8: spin46(8, 58), 11: spin46(11, 72), 15: spin46(15, 76), 19: spin46(19, 66), 21: { ...spin46(21, 36), r: [4, 700, 4], Rf: [48, -100, 14], Rp: 0.4, Lf: [26, -86, 6], Lp: 0 },
    23: { b: [0, 34, 8], r: [12, 720, 0], c: [14, 0, 0], h: [-10, 0, 0], f: REST, a: 0, p: 0, k: REST, o: REST, u: [0.7, 0.6, 0.2], g: [0.4, 0.7, -0.5], w: [8, 30, 0] }, 27: { ...P.home, r: [0, 720, 0] } });
  out[46] = fuse(fuse(stays(27), kick, 1, 3), stays(27), 22, 27);
  for (let f = 1; f <= 27; f++) out[46].l[f][0] = [0, 0, z46.l[f][0][2]];
  out[46].sounds = [...snd(46), { ...snd(46)[1], f: 18 }].sort((a, b) => a.f - b.f);

  // ---- finisher: an archer. The left arm, the one with the small bow, points at the enemy; the right hand takes the string and draws it
  // to the cheek; the arrow leaves at SHOT
  const aim = { b: [0, 12, 0], r: [0, 50, 0], c: [0, 25, 0], h: [0, -70, 0], Lf: [34, -59, -14], Rf: [38, -59, 26], k: [0.3, 0], o: 20, Lu: [0.89, -0.04, -0.45], Lg: [0.89, -0.05, -0.45], Lt: -90, s: [40, 80] };
  const nock = { Ru: [-0.3, 0.12, -0.94], Rg: [-0.95, -0.06, -0.3] }, drawn = { Ru: [0.92, -0.12, -0.36], Rg: [-0.9, -0.16, -0.4] };
  out[56] = act({ N: 60, sounds: [], breath: 0, flap: (f) => [0, 9 * Math.sin(f * 0.3) * Math.min(1, (60 - f) / 10), 0] }, {
    1: { ...P.home, r: [0, 0, 0] }, 9: { ...aim, Lu: [0.7, 0.6, -0.4], Lg: [0.6, 0.5, -0.6], Ru: [0.4, 0.7, -0.6], Rg: [-0.6, 0.3, -0.74], w: [0, 10, 0] }, 16: { ...aim, ...nock, w: [4, -12, 0] }, 19: { ...aim, ...nock },
    32: { ...aim, ...drawn, b: [0, 18, 8], c: [-3, 25, 0], w: [10, 34, 0] }, [SHOT]: { ...aim, ...drawn, b: [0, 19, 9], c: [-3, 25, 0], w: [10, 38, 0] },
    [SHOT + 2]: { ...aim, b: [0, 12, 2], Ru: [0.95, -0.1, 0.1], Rg: [0.5, -0.5, 0.5], Lu: [0.88, -0.12, -0.45], Lg: [0.88, -0.13, -0.45], w: [6, -22, 0] }, 51: { ...aim, Ru: [0.93, 0.05, 0.2], Rg: [0.7, -0.1, 0.6], w: [4, -6, 0] }, 60: { ...P.home, r: [0, 0, 0] } });
  out[56] = { ...fuse(fuse(stays(60), out[56], 1, 6), stays(60), 52, 60), loops: [] };   // without the loop of the pose it starts from
  return out;
}
