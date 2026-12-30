// Animations written by hand for a body with two arms, two legs and a tail: poses at some frames, given by numbers that say where
// things are and not by the rotation of each bone. The hand does not bend against the forearm, as big gloves come off the wrist, but when
// the palm lies on something.
//
// Every number is a channel with its own keys, so a pose only has to give what changes. Lengths are in units of the model, angles in
// degrees; forward is -z and up is -y. For the arms and the feet the first number points out of the body.
//   b   place of the body, from where it stands       r   how the body turns: forward, to the side, sideways
//   yaw where the whole Digimon looks                 h   how the head turns, seen from the body
//   Lu Ru   where the upper arm points                Lg Rg   where the glove points              Lp Rp   where the palm looks
//   Lt Rt   where the claws are, seen from the middle of the feet, instead of the two directions above; Lk Rk: where the elbow points
//   Ls Rs   where the middle of the palm is, flat on the ground with the claws ahead, instead of all of the above; Le Re: how much the
//           claws turn down from there (-90: the palm on a wall ahead); Lw Rw: how much of this is used, 0 to 1
//   Lf Rf   place of the foot                         La Ra   how the foot tilts (toes down)
//   t   the tail, seen from the feet: up, to the side, how much each joint adds to both, and how much of all this is used
import * as A from "./anim.js";
import { ik } from "./fix.js";

const D = Math.PI / 180, dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2], len = (a) => Math.hypot(...a), unit = (a) => { const l = len(a) || 1; return a.map((x) => x / l); };
const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]], sub = (a, b) => a.map((x, i) => x - b[i]), add = (a, b) => a.map((x, i) => x + b[i]);
const X = (a) => [1, 0, 0, 0, Math.cos(a), -Math.sin(a), 0, Math.sin(a), Math.cos(a)], Y = (a) => [Math.cos(a), 0, Math.sin(a), 0, 1, 0, -Math.sin(a), 0, Math.cos(a)], Z = (a) => [Math.cos(a), -Math.sin(a), 0, Math.sin(a), Math.cos(a), 0, 0, 0, 1];
const turn = ([x, y, z]) => A.mul(Y(y * D), A.mul(X(x * D), Z(z * D)));
// axes of a direction and of the side that looks to `n`
export const basis = (g, n) => { const a = unit(g), c = unit(cross(a, n)), b = cross(c, a); return [a[0], b[0], c[0], a[1], b[1], c[1], a[2], b[2], c[2]]; };
export const align = (a, b) => {
  const u = unit(a), v = unit(b), c = cross(u, v), s = len(c), k = Math.atan2(s, dot(u, v)) / 2;
  return s < 1e-6 ? [1, 0, 0, 0, 1, 0, 0, 0, 1] : A.qm([...c.map((x) => x / s * Math.sin(k)), Math.cos(k)]);
};
const copy = (c) => ({ ...c, bytes: undefined, r: c.r.map((f) => f.map((x) => x.slice())), l: c.l.map((f) => f.map((x) => x.slice())) });

// value of a channel at a frame, going smoothly through its keys and never past them; `loop`: [first, last] frame of a cycle
export function track(keys, f, loop) {
  let K = keys;
  if (loop) { const T = loop[1] - loop[0]; K = [-1, 0, 1].flatMap((n) => keys.map(([x, v]) => [x + n * T, v])).filter((k, i, a) => !i || k[0] > a[i - 1][0]); }
  if (f <= K[0][0]) return K[0][1];
  if (f >= K.at(-1)[0]) return K.at(-1)[1];
  let i = 0;
  while (f > K[i + 1][0]) i++;
  const [x0, a] = K[i], [x1, b] = K[i + 1], h = x1 - x0, k = (f - x0) / h;
  const slope = (j, q) => {
    if (j <= 0 || j >= K.length - 1) return 0;
    const l = (K[j][1][q] - K[j - 1][1][q]) / (K[j][0] - K[j - 1][0]), r = (K[j + 1][1][q] - K[j][1][q]) / (K[j + 1][0] - K[j][0]);
    return l * r <= 0 ? 0 : 2 * l * r / (l + r);
  };
  return a.map((x, q) => { const y = b[q], m = slope(i, q) * h, n = slope(i + 1, q) * h; return x * (1 + 2 * k) * (1 - k) ** 2 + m * k * (1 - k) ** 2 + y * k * k * (3 - 2 * k) + n * k * k * (k - 1); });
}

// rest: { r, l } the pose where nothing is changed; arms, legs: [[left], [right]]; tail: bones; head: bone; idle: clip that moves the tail
export function puppet(M, { rest, arms, legs, tail, head, idle }) {
  const W0 = A.world(M, rest.r, rest.l), back = A.tr(W0[1].M);
  const side = arms.map((L) => Math.sign(W0[L[0]].t[0])), out = (s, v) => [v[0] * s, v[1], v[2]];
  const palm = arms.map((L) => { const w = W0[L[2]], m = M.V[L[2]].reduce((s, p) => add(s, p), [0, 0, 0]).map((x) => x / M.V[L[2]].length); return add(A.ap(w.M, m), w.t); });
  const home = {
    b: [0, 0, 0], r: [0, 0, 0], yaw: [0], h: [0, 0, 0], t: [0, 0, 0, 0, 0],
    ...Object.fromEntries(arms.flatMap((L, i) => { const n = "LR"[i], u = unit(sub(W0[L[1]].t, W0[L[0]].t)), g = unit(sub(palm[i], W0[L[1]].t)); return [[n + "u", out(side[i], u)], [n + "g", out(side[i], g)], [n + "p", [-0.7, 0.7, 0]], [n + "t", null], [n + "k", [1, -0.6, 0.6]], [n + "s", null], [n + "e", [0]], [n + "w", [1]]]; })),
    ...Object.fromEntries(legs.flatMap((L, i) => [["LR"[i] + "f", out(side[i], W0[L[2]].t)], ["LR"[i] + "a", [0]]]))
  };
  const still = Object.fromEntries(Object.entries(home).filter(([k]) => !/^[LR][tksew]$/.test(k)));
  const set = (o, f, W, b, R) => {       // R: rotation in the world
    o.r[f][b] = A.angles(A.mul(A.tr(W[M.par[b]].M), R), f > 1 ? o.r[f - 1][b] : rest.r[b], 1e-6);
    W[b] = { M: R, t: add(A.ap(W[M.par[b]].M, o.l[f][b]), W[M.par[b]].t) };
  };
  // length of the upper arm, and from the elbow to the claws
  const long = arms.map((L, i) => { const e = W0[L[1]].t, d = unit(sub(palm[i], e)); return [len(sub(e, W0[L[0]].t)), Math.max(...M.V[L[2]].map((p) => dot(sub(add(A.ap(W0[L[2]].M, p), W0[L[2]].t), e), d)))]; });
  const reach = (i, T, S, to, pole, [a, b] = long[i]) => {       // both directions, seen from the body
    const B = A.tr(T), d = sub(to, S), n = Math.max(b - a + 2, Math.min(a + b - 2, len(d))), x = unit(d), y = unit(sub(pole, x.map((q) => q * dot(x, pole))));
    const c = (a * a + n * n - b * b) / (2 * a * n), s = Math.sqrt(Math.max(0, 1 - c * c)), u = x.map((q, j) => q * c + y[j] * s), g = unit(x.map((q, j) => q * n - u[j] * a));
    return [A.ap(B, u), A.ap(B, g)];
  };
  // the palm: its axes in each bone of the glove (claws ahead, palm down), its middle seen from the wrist
  const sole = arms.map((L, i) => {
    const h = L[2], g = unit(M.V[h].reduce((s, p) => p[1] > s[1] ? p : s)).map((x, q) => q === 1 ? 1 : 0), p = A.ap(A.tr(W0[h].M), out(side[i], home["LR"[i] + "p"])), n = [Math.sign(p[0]), 0, 0];
    const far = Math.max(...M.V[h].map((x) => dot(x, n))), flat = M.V[h].filter((x) => dot(x, n) > far - 5), up = A.mul(A.tr(W0[L[1]].M), W0[h].M);
    return { at: [0, 1, 2].map((q) => q ? flat.reduce((s, x) => s + x[q], 0) / flat.length : n[0] * far), hand: A.tr(basis(g, n)), fore: A.tr(basis(rest.l[h], A.ap(up, n))), long: [long[i][0], len(rest.l[h])] };
  });
  const stand = (o, f, W, i, v) => {
    const L = arms[i], n = "LR"[i], s = side[i], P = sole[i], e = v(n + "e")[0] * D, k = Math.min(1, v(n + "w")[0]), T = A.mul(W[1].M, back), S = W[L[0]].t, was = L.map((b) => W[b].M);
    const g = [0, Math.sin(e), -Math.cos(e)], down = [0, Math.cos(e), Math.sin(e)], hand = A.mul(basis(g, down), P.hand), wrist = sub(out(s, v(n + "s")), A.ap(hand, P.at));
    const [u, w] = reach(i, T, S, wrist, out(s, v(n + "k")), P.long).map((d) => A.ap(T, d)), across = cross(g, down);
    const now = [A.mul(align(unit(sub(W[L[1]].t, S)), u), was[0]), A.mul(basis(w, cross(across, w)), P.fore), hand];
    L.forEach((b, j) => {
      let p = A.quat(A.angles(was[j], [0, 0, 0], 1e-6)), q = A.quat(A.angles(now[j], [0, 0, 0], 1e-6));
      if (p.reduce((a, x, z) => a + x * q[z], 0) < 0) q = q.map((x) => -x);
      set(o, f, W, b, k === 1 ? now[j] : A.qm(unit(p.map((x, z) => x + (q[z] - x) * k))));
    });
  };
  const arm = (o, f, W, i, v) => {
    const L = arms[i], n = "LR"[i], s = side[i], T = A.mul(W[1].M, back), tip = v(n + "t"), was = (k) => out(s, home[n + k]);
    o.l[f][L[0]] = rest.l[L[0]].slice();
    const S = add(A.ap(W[1].M, o.l[f][L[0]]), W[1].t), two = tip && reach(i, T, S, out(s, tip), out(s, v(n + "k"))), at = (k) => !two || k === "p" ? out(s, v(n + k)) : two[k === "u" ? 0 : 1];
    set(o, f, W, L[0], A.mul(T, A.mul(align(was("u"), at("u")), W0[L[0]].M)));
    const G = A.mul(T, A.mul(basis(at("g"), at("p")), A.tr(basis(was("g"), was("p")))));
    for (const b of L.slice(1)) { o.l[f][b] = rest.l[b].slice(); set(o, f, W, b, A.mul(G, W0[b].M)); }
    if (v(n + "s") && v(n + "w")[0] > 0) stand(o, f, W, i, v);
  };
  const tracks = (keys) => {
    const t = {};
    for (const f of Object.keys(keys).map(Number).sort((a, b) => a - b)) for (const [k, v] of Object.entries(keys[f] === "rest" ? still : keys[f])) for (const n of k in home ? [k] : ["L" + k, "R" + k]) {
      const T = t[n] = t[n] || [];
      if (T.length && T.at(-1)[0] === f) T.pop();       // "Lu" after "u" is only for the left one
      T.push([f, v === "rest" ? home[n] : [].concat(v)]);
    }
    return t;
  };
  const cycle = (c) => { const p = c.loops.find((x) => x.c === 255); return p && p.s === 1 && p.e === c.N ? [1, c.N] : null; };
  const close = (o) => { for (const p of o.loops) if (p.e <= o.N) for (let b = 1; b < M.n; b++) { o.r[p.e][b] = o.r[p.s][b].slice(); o.l[p.e][b] = o.l[p.s][b].slice(); } return o; };

  // The arms of an animation that already has the rest, and the head when the keys give it. `keys`: { frame: { channel: value } }
  function wave(c, keys) {
    const o = copy(c), t = tracks(keys), loop = cycle(c);
    for (let f = 1; f <= c.N; f++) { const W = A.world(M, c.r[f], c.l[f]); if (t.h) set(o, f, W, head, A.mul(A.mul(W[1].M, back), A.mul(turn(track(t.h, f, loop)), W0[head].M))); arms.forEach((_, i) => arm(o, f, W, i, (k) => t[k] ? track(t[k], f, loop) : home[k])); }
    return close(o);
  }
  // A whole animation. `root`: place of the Digimon in each frame, when it moves
  function act({ N, loops = [], sounds = [], root = null }, keys) {
    const t = tracks(keys), o = { N, loops, sounds, tex: [], r: [], l: [] }, loop = cycle(o), T0 = idle.N - 1;
    for (let f = 1; f <= N; f++) {
      const v = (k) => t[k] ? track(t[k], f, loop) : home[k];
      o.r[f] = rest.r.map((x) => x.slice()); o.l[f] = rest.l.map((x) => x.slice());
      if (root) { o.r[f][0] = root.r[f][0].slice(); o.l[f][0] = root.l[f][0].slice(); }
      const W = [{ M: [1, 0, 0, 0, 1, 0, 0, 0, 1], t: [0, 0, 0] }];
      o.l[f][1] = add(W0[1].t, v("b")).map((x) => Math.round(x + 1e-6));
      set(o, f, W, 1, A.mul(turn(v("r")), W0[1].M));
      const T = A.mul(W[1].M, back);
      set(o, f, W, head, A.mul(T, A.mul(turn(v("h")), W0[head].M)));
      arms.forEach((_, i) => arm(o, f, W, i, v));
      const k = v("t"), g = 1 + (f - 1) % T0;
      let up = k[0], to = k[1];
      const free = loop && N - 1 !== T0 ? 1 : g;       // a cycle of another length cannot take the tail of the standing one
      for (const b of tail) {
        const next = M.V[b].reduce((a, p) => len(p) > len(a) ? p : a, [0, 0, 1]);
        o.r[f][b] = idle.r[free][b].slice(); o.l[f][b] = rest.l[b].slice();
        const P = W[M.par[b]], own = A.mul(P.M, A.rot(o.r[f][b])), aim = [Math.sin(to * D) * Math.cos(up * D), -Math.sin(up * D), Math.cos(to * D) * Math.cos(up * D)];
        const mine = A.mul(align(A.ap(own, next), aim), own);
        if (k[4] > 0) {
          let p = A.quat(A.angles(own, [0, 0, 0], 1e-6)), q = A.quat(A.angles(mine, [0, 0, 0], 1e-6));
          if (p.reduce((s, x, i) => s + x * q[i], 0) < 0) q = q.map((x) => -x);
          set(o, f, W, b, A.qm(unit(p.map((x, i) => x + (q[i] - x) * k[4]))));
        } else set(o, f, W, b, own);
        up += k[2]; to += k[3];
      }
      legs.forEach((L, i) => { const n = "LR"[i]; ik(M, o, f, L, out(side[i], v(n + "f")), A.mul(X(v(n + "a")[0] * D), W0[L[2]].M)); });
      const y = v("yaw")[0];
      if (y) { o.l[f][1] = A.ap(Y(y * D), o.l[f][1]).map((x) => Math.round(x + 1e-6)); o.r[f][1] = A.angles(A.mul(Y(y * D), W[1].M), f > 1 ? o.r[f - 1][1] : rest.r[1], 1e-6); }
    }
    return close(o);
  }
  // Takes the bend out of the wrists of an animation, lifts the gloves and the feet that go into the ground and turns the arms away from
  // the body where they go into it. `inside(W, i)`: how deep the glove of the arm i is; `most`: how much of it does not matter
  function loosen(c, inside, most = 3) {
    const o = copy(c), S = [], push = arms.map(() => []), lift = arms.map(() => []), FLOOR = 3;
    const low = (W, L) => Math.max(...L.flatMap((b) => M.V[b].map((p) => A.ap(W[b].M, p)[1] + W[b].t[1])));
    const at = (f, i, k, y) => (n) => { const v = S[f][i][n.slice(1)]; return !v ? home[n] : n[1] === "p" ? v : unit([v[0] + k, v[1], v[2]].map((x, q) => n[1] === "g" ? x - y * S[f][i].down[q] : x)); };
    for (let f = 1; f <= c.N; f++) {
      const W = A.world(M, c.r[f], c.l[f]), B = A.mul(W0[1].M, A.tr(W[1].M));
      S[f] = arms.map((L, i) => {
        const to = (p) => out(side[i], unit(A.ap(B, p))), G = A.mul(W[L[1]].M, A.tr(W0[L[1]].M)), dir = (n) => A.ap(G, out(side[i], home["LR"[i] + n]));
        return { u: to(sub(W[L[1]].t, W[L[0]].t)), g: to(dir("g")), p: to(dir("p")), down: to([0, 1, 0]) };
      });
      arms.forEach((L, i) => {
        let y = 0, k = 0;
        for (; y < 2; y += 0.1) { arm(o, f, W, i, at(f, i, 0, y)); if (low(W, L.slice(1)) < FLOOR) break; }
        for (; k < 2; k += 0.1) { arm(o, f, W, i, at(f, i, k, y)); if (inside(W, i) < most) break; }
        push[i][f] = k; lift[i][f] = y;
      });
    }
    const once = !c.loops.some((p) => p.s === 1), wide = (a, f) => { let s = 0; for (let q = -3; q <= 3; q++) s = Math.max(s, a[Math.max(1, Math.min(c.N, f + q))] * (1 - Math.abs(q) / 4)); return once ? s * Math.min(1, (f - 1) / 3, (c.N - f) / 3) : s; };
    for (let f = 1; f <= c.N; f++) {
      const W = A.world(M, c.r[f], c.l[f]);
      arms.forEach((_, i) => arm(o, f, W, i, at(f, i, wide(push[i], f), wide(lift[i], f))));
      for (const L of legs) { const y = low(W, L.slice(2)) - FLOOR, t = W[L[2]].t; if (y > 0) ik(M, o, f, L, [t[0], t[1] - y, t[2]], W[L[2]].M); }
    }
    return close(o);
  }
  // the same pose with the directions of the arms seen from the enemy, whatever the body does: they are given seen from the ground
  const facing = (pose) => {
    const T = A.tr(turn(pose.r || [0, 0, 0])), o = { ...pose };
    for (const [i, n] of ["L", "R"].entries()) for (const k of ["u", "g", "p"]) { const v = pose[n + k] || pose[k]; if (v) o[n + k] = out(side[i], A.ap(T, out(side[i], v))); }
    for (const k of ["u", "g", "p"]) delete o[k];
    return o;
  };
  return { act, wave, loosen, facing, home: still, W0 };
}
