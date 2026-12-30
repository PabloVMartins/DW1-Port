import { convert, sample } from "../lib/own.js";
import { parse } from "../lib/dw1.js";
import { pose } from "../lib/pose.js";
import * as A from "../lib/anim.js";
import { feet, arms, loops, tail, still } from "../lib/fix.js";
// How the player walks: the slope of the foot in each frame of his walk (Digimon World).
async function gaitOf(L) {
  const m = await L.find((x) => x.num === 0).load(), n = m.bones.length, c = m.clips.find((c2) => c2.id === 2);
  const o = [];
  const pts = (b) => {
    const P = [];
    for (const t of m.tris) if (t.b === b) for (const p of t.p) P.push(p);
    return P;
  };
  for (const [h, a] of [[11, 13], [14, 16]]) {
    const leg = [];
    const P = pts(a);
    let ref = null, best = 1e9;
    for (let f = 0; f < 20; f++) {
      const W = pose(m, c.trs, f), w = W[a], Y = P.map((p) => w.M[3] * p[0] + w.M[4] * p[1] + w.M[5] * p[2] + w.t[1]);
      leg.push({ w, z: w.t[2] - W[h].t[2], y: w.t[1] - W[h].t[1], lo: Math.max(...Y) });
    }
    const fl = leg.map((l) => {
      const Y = P.map((p) => l.w.M[3] * p[0] + l.w.M[4] * p[1] + l.w.M[5] * p[2] + l.w.t[1]), mx = Math.max(...Y);
      return Y.filter((y) => y > mx - 4).length;
    });
    const r = leg[fl.indexOf(Math.max(...fl))].w.M;
    const ang = (M) => {
      const d = (i, j) => [0, 1, 2].reduce((s, k) => s + M[i * 3 + k] * r[j * 3 + k], 0);
      return Math.atan2(d(2, 1), d(2, 2)) * 180 / Math.PI;
    };
    o.push(leg.map((l) => ({ z: l.z, y: l.y, lo: l.lo, p: ang(l.w.M) })));
  }
  return o;
}
// The animations by number in Digimon World: from Digital Card Battle (cut), from Rumble Arena (rcut) or ours.
async function takes({ dcbList, raList, dwList }) {
  const m = await dcbList.find((x) => x.num === 148).load(), n = m.bones.length, C = m.clips, SC = 250 / 253, D = Math.PI / 180;
  const eul = (x, y, z) => {
    const q = (a, i) => {
      const r = [0, 0, 0, Math.cos(a * D / 2)];
      r[i] = Math.sin(a * D / 2);
      return r;
    }, mul = (a, b) => [a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1], a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0], a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3], a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]];
    return mul(mul(q(x, 0), q(y, 1)), q(z, 2));
  };
  const mix = (A2, B, k) => A2.map((a, i) => {
    let q = B[i][1];
    if (a[1].reduce((s, x, j) => s + x * q[j], 0) < 0) q = q.map((x) => -x);
    const r = a[1].map((x, j) => x + (q[j] - x) * k), l = Math.hypot(...r);
    return [a[0].map((x, j) => x + (B[i][0][j] - x) * k), r.map((x) => x / l)];
  });
  const smooth = (k) => k <= 0 ? 0 : k >= 1 ? 1 : k * k * (3 - 2 * k);
  const low = (fr) => {
    const t = new Float32Array(n * 10);
    fr.forEach((e, b) => t.set([...e[0], ...e[1], 1, 1, 1], b * 10));
    const W = pose(m, t, 0);
    let y = -1e9;
    for (const q of m.tris) for (const p of q.p) {
      const w = W[q.b];
      y = Math.max(y, w.M[3] * p[0] + w.M[4] * p[1] + w.M[5] * p[2] + w.t[1]);
    }
    return y;
  };
  // Standing: our own pose, breathing and swinging the tail; the feet stay on the ground.
  function neutral(k) {
    const s = Math.sin(k * 2 * Math.PI), c = Math.cos(k * 2 * Math.PI), r = m.rest.map((t) => [t.slice(), [0, 0, 0, 1]]), R2 = (b, ...e) => {
      r[b][1] = eul(...e);
    };
    R2(1, 1.5 + 1.5 * s, 0, 0);
    R2(2, -1.5 - 1.5 * s, 0, 0);
    R2(4, 2 + 2 * s, 0, -20 - 1.5 * s);
    R2(7, 2 + 2 * s, 0, 20 + 1.5 * s);
    R2(5, -25 - 3 * s, 0, 0);
    R2(8, -25 - 3 * s, 0, 0);
    R2(10, 4, 5 * c, 0);
    R2(11, 3, 7 * s, 0);
    R2(12, 3, 8 * s, 0);
    const d = 2.2 * (1 + s) / 2, a = d * 1.1;
    for (const [b, z] of [[13, -3], [16, 3]]) {
      R2(b, -a * 1.6, 0, z);
      R2(b + 1, a * 2.6, 0, 0);
      R2(b + 2, -a, 0, -z);
    }
    r[0][0] = [0, -92, 0];
    r[0][0][1] -= low(r);
    return r;
  }
  // Pushing: body, head, arms, elbows and hands, in degrees.
  const PUSH = [26, -24, -100, 8, -12, 0];
  const guard = sample(m, C[0], 0);
  // keys: [frame here, frame in the original]; inn/out = frames that blend from/to another pose.
  function cut(c, N, keys, { inn = 0, out = 0, from = guard, to = guard, ground = 0, root = 0 } = {}) {
    const F = [], o = sample(m, C[c], keys[0][1])[0][0];
    for (let f = 1; f <= N; f++) {
      let i = 0;
      while (i < keys.length - 2 && f > keys[i + 1][0]) i++;
      const [a, A2] = keys[i], [b, B] = keys[i + 1], k = Math.max(0, Math.min(1, (f - a) / (b - a)));
      let r = sample(m, C[c], A2 + (B - A2) * k);
      r[0][0][0] = root ? r[0][0][0] - o[0] : 0;
      r[0][0][2] = root ? r[0][0][2] - o[2] : 0;
      if (ground) {
        const y = low(r);
        if (y > 0 || ground === 2) r[0][0][1] -= y;
      }
      if (inn && f <= inn) r = mix(from, r, smooth((f - 1) / inn));
      if (out && f > N - out) r = mix(r, to, smooth((f - (N - out)) / out));
      F.push(r);
    }
    return F;
  }
  guard[0][0][0] = 0;
  guard[0][0][2] = 0;
  const N0 = Array.from({ length: 41 }, (_, i) => neutral(i / 40)), rest = N0[0], T = {};
  // 0 standing, 33 battle guard, 11 greeting, 37 defending, 40 hurt, 42 victory, 43 falling, 44 getting up, 49 and 50 finisher.
  T[0] = { frames: N0, loop: [1, 41] };
  {
    const F = cut(0, 33, [[1, 0], [33, 48]]);
    F[32] = F[0];
    T[33] = { frames: F, loop: [1, 33] };
  }
  T[11] = { frames: cut(6, 38, [[1, 44], [38, 99]], { inn: 4, out: 6, from: rest, to: rest }), sounds: [[14, 817]] };
  {
    const flip = (q) => [q[0], -q[1], -q[2], q[3]], qm = (a, b) => [a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1], a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0], a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3], a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]];
    const shield = ([src, yaw, up, el, lean, head]) => {
      const r = mix(guard, guard, 0), a = sample(m, C[0], src), L = [qm(eul(up, yaw, 0), a[4][1]), qm(eul(el, 0, 0), a[5][1]), a[6][1]];
      L.forEach((q, i) => {
        r[4 + i][1] = q;
        r[7 + i][1] = flip(q);
      });
      r[0][1] = eul(0, 0, 0);
      r[1][1] = eul(lean, 0, 0);
      r[2][1] = eul(head, 0, 0);
      r[0][0][1] -= low(r);
      return r;
    };
    const G = shield([12, 38, -10, 10, -4, 6]), hit = shield([12, 38, -10, 10, -9, 5]);
    // the game starts it at the blow: as in the originals, the first frame is already the whole guard; then the blow pushes him
    T[37] = { frames: Array.from({ length: 9 }, (_, i) => i < 4 ? mix(G, hit, smooth(Math.min(1, i / 2))) : mix(hit, G, smooth(Math.min(1, (i - 3) / 3)))) };
  }
  T[40] = { frames: cut(4, 41, [[1, 0], [41, 58]], { inn: 2, out: 4 }), sounds: [[9, 258]] };
  T[42] = { frames: cut(6, 58, [[1, 0], [58, 99]], { inn: 3, out: 5 }), sounds: [[8, 1077], [42, 1077]] };
  T[43] = { frames: cut(5, 27, [[1, 56], [27, 88]], { inn: 3, ground: 1 }), sounds: [[18, 260]] };
  const down = T[43].frames[26];
  T[44] = { frames: cut(4, 30, [[1, 30], [12, 34], [30, 58]], { inn: 11, from: down, out: 3, ground: 1 }) };
  T[49] = { frames: cut(1, 47, [[1, 28], [10, 46], [17, 64], [21, 84], [25, 102], [33, 118], [47, 120]], { inn: 4, out: 12 }), sounds: [[9, 1078], [25, 1079]] };
  T[50] = { frames: cut(1, 40, [[1, 2], [12, 34], [17, 84], [21, 102], [30, 118], [40, 120]], { inn: 3, out: 9 }), sounds: [[3, 1078], [21, 1079]] };
  // Both models have the same base pose; in Rumble Arena he faces +Z, here -Z.
  const R = await raList.find((x) => x.name === "Veemon").load(), MAP = [0, 1, 2, 3, 6, 7, -1, 4, 5, -1, 8, 9, 10, 14, 15, 16, 11, 12, 13], rc = (i) => R.clips.find((x) => x.id === i);
  const raw = (c, f) => {
    const q = sample(R, rc(c), f);
    const r = m.rest.map((t, b) => {
      const s = MAP[b], Q = s < 0 ? [0, 0, 0, 1] : q[s][1];
      return [t.slice(), [-Q[0], Q[1], -Q[2], Q[3]]];
    });
    r[0][0] = [0, q[0][0][1], 0];
    return r;
  };
  const KY = (() => {
    const r = raw(0, 0);
    return -low(r);
  })(), ra = (c, f) => {
    const r = raw(c, f);
    r[0][0][1] += KY;
    return r;
  };
  function rcut(c, N, keys, { inn = 0, out = 0, from = guard, to = guard } = {}) {
    const F = [];
    for (let f = 1; f <= N; f++) {
      let i = 0;
      while (i < keys.length - 2 && f > keys[i + 1][0]) i++;
      const [a, A2] = keys[i], [b, B] = keys[i + 1], k = Math.max(0, Math.min(1, (f - a) / (b - a)));
      let r = ra(c, A2 + (B - A2) * k);
      const y = low(r);
      if (y > 0) r[0][0][1] -= y;
      if (inn && f <= inn) r = mix(from, r, smooth((f - 1) / inn));
      if (out && f > N - out) r = mix(r, to, smooth((f - (N - out)) / out));
      F.push(r);
    }
    return F;
  }
  const cyc = (c, N, F) => Array.from({ length: N + 1 }, (_, f) => {
    const x = f % N * F / N;
    return x > F - 1 ? mix(ra(c, F - 1), ra(c, 0), x - F + 1) : ra(c, x);
  });
  const steps = (N, keys) => {
    const z = (f) => {
      let i = 0;
      while (i < keys.length - 2 && f > keys[i + 1][0]) i++;
      const [a, A2] = keys[i], [b, B] = keys[i + 1];
      return A2 + (B - A2) * Math.max(0, Math.min(1, (f - a) / (b - a)));
    };
    return Array.from({ length: N - 1 }, (_, i) => Math.round(z(i + 2)) - Math.round(z(i + 1)));
  };
  {
    const F = cyc(1, 10, 15), lo = Math.max(...F.map(low));
    F.forEach((r) => {
      r[0][0][1] -= lo;
    });
    // 4 and 36 running.
    T[4] = { frames: F, loop: [1, 11], move: -40, sounds: [[1, 268], [6, 268]] };
    T[36] = T[4];
  }
  const gait = await gaitOf(dwList), FOOT = (b) => {
    const P = [];
    for (const t of m.tris) if (t.b === b) for (const p of t.p) P.push(p);
    return P;
  };
  const tilt = (u) => {
    const x = (u % 1 + 1) % 1 * 20 + 10, g = gait[0], a = g[Math.floor(x) % 20].p, b = g[(Math.floor(x) + 1) % 20].p;
    return a + (b - a) * (x % 1);
  };
  // While a foot touches the ground it does not slide: it turns around the heel or the toes, and the leg reaches the ankle.
  function walk(N, speed, { T0 = 0.56, front = -46, drop = 9, up = 0.45, down: down2 = 0.65, clear = 14, arm = 26, lean = 3, head = -3, sway = 6 } = {}) {
    const F = [];
    const l1 = Math.hypot(42, 27), l2 = Math.hypot(22, 21), p0 = Math.atan2(-27, 42), q0 = Math.atan2(21, 22);
    let over = 0;
    const leg = (ty, tz) => {
      const h = Math.hypot(ty, tz), d = Math.max(20, Math.min(l1 + l2 - 0.5, h));
      over = Math.max(over, h - l1 - l2);
      const rel = Math.acos(Math.max(-1, Math.min(1, (d * d - l1 * l1 - l2 * l2) / (2 * l1 * l2)))), b = rel - (q0 - p0), y = 42 + 22 * Math.cos(b) - 21 * Math.sin(b), z = -27 + 22 * Math.sin(b) + 21 * Math.cos(b);
      return [(Math.atan2(tz, ty) - Math.atan2(z, y)) / D, b / D];
    };
    const ph = (u) => u < T0 ? u / T0 * 0.7 : 0.7 + (u - T0) / (1 - T0) * 0.3, pit = (u) => {
      const a = tilt(ph(u));
      return a > 0 ? a * up : a * down2;
    };
    const spot = (P, u) => {
      const a = pit(u) * D, c = Math.cos(a), s = Math.sin(a), lo = Math.max(...P.map((p) => p[1] * c - p[2] * s)), flat = Math.max(...P.map((p) => p[1])), tip = P.reduce((x, p) => p[2] < x[2] ? p : x), heel = P.reduce((x, p) => p[2] > x[2] ? p : x), piv = a > 0 ? tip : heel;
      return { a: pit(u), y: flat - lo, dz: piv[2] - (piv[1] * s + piv[2] * c) };
    };
    for (let f = 0; f <= N; f++) {
      const t = f % N / N, r = neutral(0), w = 2 * Math.PI * t, dn = drop + 1.2 * Math.cos(2 * w);
      r[0][0][1] = N0y + dn;
      for (const [h, o] of [[13, 0], [16, 0.5]]) {
        const u = (t + o) % 1, P = FOOT(h + 2);
        let z, y, a;
        const at = (v) => {
          const q = spot(P, v);
          return [front + speed * N * v + q.dz, q.y, q.a];
        };
        if (u < T0) [z, y, a] = at(u);
        else {
          const k = (u - T0) / (1 - T0), A2 = at(T0), B = at(0), q = spot(P, u), e = smooth(k);
          z = A2[0] + (B[0] - A2[0]) * e;
          a = q.a;
          y = q.y - clear * Math.sin(Math.PI * k);
        }
        const [x1, x2] = leg(64 - dn + y, z);
        r[h][1] = eul(x1, 0, 0);
        r[h + 1][1] = eul(x2, 0, 0);
        r[h + 2][1] = eul(a - x1 - x2, 0, 0);
      }
      const sw = Math.cos(w - 0.35);
      r[0][1] = eul(0, 4 * sw, 0);
      r[1][1] = eul(lean, -(sway + 2) * sw, 0);
      r[2][1] = eul(head, 4 * sw, 0);
      r[4][1] = eul(4 + arm * sw, 0, -7);
      r[7][1] = eul(4 - arm * sw, 0, 7);
      r[5][1] = eul(-22, 0, 0);
      r[8][1] = eul(-22, 0, 0);
      r[10][1] = eul(4, -7 * sw, 0);
      r[11][1] = eul(3, -9 * sw, 0);
      r[12][1] = eul(3, -10 * sw, 0);
      F.push(r);
    }
    return F;
  }
  const N0y = (() => {
    const r = neutral(0);
    for (let b = 13; b < 19; b++) r[b][1] = [0, 0, 0, 1];
    r[0][0][1] = -92;
    return -92 - low(r);
  })();
  // 2 and 35 walking, 3 walking tired.
  T[2] = { frames: walk(12, 22), loop: [1, 13], move: -22, sounds: [[1, 268], [7, 268]] };
  T[35] = T[2];
  T[3] = { frames: walk(16, 13, { arm: 12, lean: 11, head: 4, drop: 11, up: 0.33, clear: 14, front: -40 }), loop: [1, 17], move: -13, sounds: [[1, 268], [9, 268]] };
  // Panting: 1, 18 and 34 weak (poison or low HP), 14 and 19 tired.
  function pant(N, lean, head, amp, arms2 = null) {
    const F = [];
    for (let f = 0; f <= N; f++) {
      const k = f / N, s = Math.sin(k * 2 * Math.PI), r = neutral(k);
      r[1][1] = eul(lean + amp * s, 0, 0);
      r[2][1] = eul(head - amp * 1.3 * s, 0, 0);
      if (arms2) {
        const [x, z, e] = arms2;
        for (const [b, q] of [[4, -1], [7, 1]]) {
          r[b][1] = eul(x + 2 * s, 0, q * (z + 1.5 * s));
          r[b + 1][1] = eul(e - 3 * s, 0, 0);
        }
      }
      r[0][0][1] -= low(r);
      F.push(r);
    }
    return F;
  }
  T[1] = { frames: pant(20, 9, 5, 2.5, [2, 22, -34]), loop: [1, 21] };
  T[18] = T[1];
  T[14] = { frames: pant(24, 13, 8, 3, [4, 24, -36]), loop: [1, 25] };
  T[19] = { frames: pant(24, 6, 12, 1.5, [0, 20, -24]), loop: [1, 25] };
  T[34] = T[1];
  // 46 to 48: attacks from Rumble Arena; the hit is on the frame that has the sound.
  T[46] = { frames: rcut(5, 18, [[1, 0], [7, 7], [18, 15]], { inn: 3, out: 5 }), sounds: [[7, 1079]], move: steps(18, [[1, 0], [4, 0], [7, -70], [10, -70], [16, 0], [18, 0]]) };
  T[47] = { frames: rcut(10, 18, [[1, 0], [6, 1], [11, 5], [18, 19]], { inn: 3, out: 4 }), sounds: [[11, 1079]], move: steps(18, [[1, 0], [6, 0], [11, -120], [13, -120], [17, 0], [18, 0]]) };
  T[48] = { frames: rcut(6, 25, [[1, 0], [11, 9], [25, 25]], { inn: 3, out: 5 }), sounds: [[11, 1079]], move: steps(25, [[1, 0], [6, 0], [11, -90], [15, -90], [23, 0], [25, 0]]) };
  T[49].move = steps(47, [[1, 0], [16, 0], [28, -700], [34, -700], [47, -600]]);
  {
    const F = walk(20, 13.5, { T0: 0.6, front: -34, drop: 14, up: 0.5, down: 0.5, clear: 15 });
    F.forEach((r, f) => {
      const w = 2 * Math.PI * f / 20, s = Math.cos(2 * w);
      r[1][1] = eul(PUSH[0] + 1.5 * s, 0, 0);
      r[2][1] = eul(PUSH[1] - 1.5 * s, 0, 0);
      for (const [b, q] of [[4, -1], [7, 1]]) {
        r[b][1] = eul(PUSH[2] - 1.5 * s, 0, q * PUSH[3]);
        r[b + 1][1] = eul(PUSH[4] + 3 * s, 0, 0);
        r[b + 2][1] = eul(PUSH[5], 0, 0);
      }
    });
    // 27 pushing.
    T[27] = { frames: F, loop: [1, 21], move: Array.from({ length: 20 }, (_, i) => i % 2 ? -13 : -14), sounds: [[2, 268], [12, 268]] };
  }
  {
    const pose2 = (k, nod) => {
      const r = neutral(0), L = (a, b) => a + (b - a) * k;
      r[1][1] = eul(L(1.5, 16), 0, 0);
      r[2][1] = eul(L(-1.5, 8) + nod, 0, 0);
      for (const [b, q] of [[4, -1], [7, 1]]) {
        r[b][1] = eul(L(2, -14), 0, q * L(20, 30));
        r[b + 1][1] = eul(L(-25, -30), 0, 0);
      }
      for (const [b, q] of [[13, -1], [16, 1]]) {
        r[b][1] = eul(L(0, -72), 0, 0);
        r[b][1] = eul(L(0, -72), -q * L(0, 14), q * L(3, 0));
        r[b + 1][1] = eul(L(0, 40), 0, 0);
        r[b + 2][1] = eul(L(0, 20), 0, 0);
      }
      r[10][1] = eul(L(4, -2), 0, 0);
      r[11][1] = eul(L(3, -4), 0, 0);
      r[12][1] = eul(L(3, -4), 0, 0);
      return r;
    };
    const F = [];
    for (let f = 1; f <= 25; f++) {
      const k = smooth((f - 1) / 13), r = pose2(k, f < 14 ? 0 : 22 * smooth((f - 13) / 10));
      r[0][0][1] -= low(r);
      F.push(r);
    }
    // 9 sleeping, sitting down.
    T[9] = { frames: F, sounds: [[11, 816], [13, 260]] };
  }
  return convert(m, T, { scale: SC, moves: 5 });
}
// Eyes and everyday animations. The texture gets three versions of the eye (open, drooping, closed), made with the
// colors it already has; each animation changes the eye when the one of Agumon with the same number does.
// The animations that Veemon lacks are Agumon's, moved to his skeleton.
function finish(mmd, sk, T, agumon, MAPB, known, found) {
  const M = A.load(mmd, sk), D = A.load(agumon.mmd, agumon.sk);
  const at = (x, y) => 544 + (y * 256 + x >> 1), get = (x, y) => T[at(x, y)] >> (x & 1) * 4 & 15, put = (x, y, c) => {
    const o = at(x, y), s = (x & 1) * 4;
    T[o] = T[o] & ~(15 << s) | c << s;
  };
  const X = 96, W = 44, H = 36, SY = 92, LID = 5, img = Array.from({ length: H }, (_, y) => Array.from({ length: W }, (_2, x) => get(X + x, y)));
  const col = [];
  for (let x = 0; x <= 35; x++) {
    const out2 = X + x > 122, eye2 = out2 ? /* @__PURE__ */ new Set([2, 6, 7]) : /* @__PURE__ */ new Set([4, 7, 8, 9, 10, 11, 12, 13]), ys = [];
    for (let y = 0; y < 34; y++) if (eye2.has(img[y][x])) ys.push(y);
    if (ys.length > 3) col.push([x, ys[0], ys.at(-1), out2 ? 2 : 4]);
  }
  const x0 = col[0][0], x1 = col.at(-1)[0];
  const lid = (line, shut) => {
    const o = img.map((r2) => r2.slice());
    for (const [x, a, b, k] of col) {
      const L = Math.round(Math.max(a, Math.min(b - 1, line((x - x0) / (x1 - x0)))));
      for (let y = a; y <= b; y++) if (y < L) o[y][x] = LID;
      else if (y < L + 3) o[y][x] = k;
      else if (shut) o[y][x] = LID;
    }
    return o;
  };
  const half = lid((t) => 13 + 6 * t * t), closed = lid((t) => 21 + 5 * Math.sin(Math.PI * t), 1);
  [img, half, closed].forEach((I, k) => I.forEach((r2, y) => r2.forEach((c, x) => put(k * W + x, SY + y, c))));
  const eye = (f, k) => ({ f, b: [SY, k * W / 4, H, W / 4, 0, X / 4] }), KIND = { 16: 1, 24: 2 };
  const eyes = (k, N) => {
    const d = k < 46 && D.clips[k];
    const L = [];
    let was = -1;
    for (const t of d ? d.tex : []) {
      const q = KIND[t.b[1]] || 0, f = t.f === 1 ? 1 : Math.max(2, Math.round(A.place(d.N, N, t.f)));
      if (!L.length && f > 1) L.push(eye(1, 0));
      if (q !== was) L.push(eye(f, q));
      was = q;
    }
    return L.length ? L : [eye(1, 0)];
  };
  const map = MAPB, out = {};
  for (const k in M.clips) out[k] = { ...M.clips[k], bytes: void 0 };
  for (const k in D.clips) if (!out[k] && k < 46) out[k] = A.transfer(M, D, map, D.clips[k]);
  // Which repair each animation needs: TR = Agumon's, OWN = from the fights, FLOOR = feet that leave the ground.
  const TR = [5, 7, 8, 10, 12, 13, 15, 16, 17, 21, 22, 23, 24, 25, 28, 41], OWN = [11, 40, 42, 43, 44], FLOOR = [4, 36, 46, 47, 48, 49, 50], tris = {};
  for (const t of parse("v", mmd, sk, T).tris) (tris[t.b] ||= []).push(t.p);
  const rest = out[0];
  const bend = (k, b, deg, ramp = 8) => {
    const c = out[k];
    c.bytes = void 0;
    c.r = c.r.map((f) => f.map((x) => x.slice()));
    for (let f = 1; f <= c.N; f++) {
      const w = Math.max(0, Math.min(1, (f - 1) / ramp, (c.N - f) / ramp)), e = w * w * (3 - 2 * w);
      c.r[f][b] = A.angles(A.mul(A.rot(c.r[f][b]), A.rot([deg * e * 2048 / 180, 0, 0])), c.r[f][b]);
    }
  };
  for (const b of [14, 17]) {
    bend(7, b, 26);
    bend(7, b + 2, 14);
  }
  {
    const c = out[41];
    c.bytes = void 0;
    c.r = c.r.map((f) => f.map((x) => x.slice()));
    for (let f = 1; f <= c.N; f++) c.r[f][3] = c.r[f][3].map((x, i) => {
      const z = rest.r[1][3][i];
      return Math.round(z + (((x - z + 2048) % 4096 + 4096) % 4096 - 2048) * 0.5);
    });
  }
  for (const k in out) {
    const q = +k, b = TR.includes(q) ? { lift: 9 } : OWN.includes(q) ? {} : FLOOR.includes(q) ? { plant: false } : null;
    if (TR.includes(q) && q !== 28) out[k] = tail(M, out[k]);
    if (b) out[k] = feet(M, out[k], { rest, ...b });
    if (q === 33) {
      out[k] = still(M, out[k]);
      continue;
    }
    if (q === 37) continue;
    const [c, x, y] = arms(M, out[k], tris, { step: out[k].N > 30 ? 2 : 1, free: q === 37 ? [3, 4] : [], known: known && known[k], found: found && (found[k] = []) });
    out[k] = loops(M, c);
  }
  for (const k in out) out[k].tex = eyes(+k, out[k].N);
  const r = A.save(M, out);
  return r;
}


import { ARMS } from "./veemon_arms.js";
import { FIGURES, PALETTE, ICON, TEXT } from "./veemon_assets.js";
const hex = (h) => Uint8Array.from(h.match(/../g), (x) => parseInt(x, 16));
// discs: { dw1: {disc, list}, ra: {list}, dcb: {list} }. Returns { file name: bytes }.
export async function build({ dw1, ra, dcb }, step) {
  const r = await takes({ dcbList: dcb.list, raList: ra.list, dwList: dw1.list }), px = hex(FIGURES), T = r.tim;
  step(0.5);
  for (let y = 0; y < 32; y++) T.set(px.subarray(y * 16, y * 16 + 16), 544 + (96 + y) * 128 + 112);
  T.set(hex(PALETTE), 500);
  const [mmd, sk] = await dw1.list.find((x) => x.num === 3).raw(), map = TEXT.match(/^map = (.*)$/m)[1].trim().split(/\s+/).map(Number);
  const out = finish(r.mmd, r.sk, T, { mmd, sk }, map, ARMS);
  step(0.9);
  const cut = (re, sector, size) => dw1.disc.read(dw1.disc.find(re).lba + sector, size);
  return {
    "VEEMON.MMD": out,
    "VEEMON.TIM": T,
    "VEEMON_skeleton.bin": r.sk,
    "VEEMON.VHB": await cut(/VBALL\.VHB$/, 21, 12064),        // the voice of Agumon, in battle and outside
    "VEEMON_daily.VHB": await cut(/VLALL\.VHB$/, 15, 30720),
    "icon.tim": hex(ICON),
    "digimon.txt": Uint8Array.from(TEXT, (c) => c.charCodeAt(0))
  };
}
