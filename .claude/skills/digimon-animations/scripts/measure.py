"""Measures the animations of a species that is already built: feet that slide, bodies that float or sink, loops that jump, joints that open.

    python measure.py "game/New Digimon/189_Salamon"                 every animation
    python measure.py <folder> --anim 2 3 4 --frames                 frame by frame
    python measure.py <folder> --against <folder of the old build>   only the animations that changed, old -> new
    python measure.py <folder> --bones 11 14                          slide, sink and up of these bones only: the feet when it walks, the body when it lies
    python measure.py <folder> --bend 5 8                            how far these bones turn from the standing pose (wrists)

Needs no disc and changes nothing. Same arithmetic as converter/lib/anim.js; sizes of bones (squash and stretch of the babies) are left out.
Units of the game; y grows downwards and the ground is 0. The animations that the .MMD lacks are made by the game and do not appear."""
import argparse, math, os, struct, sys

U, NEAR = math.pi / 2048, -10       # NEAR: a point below this height touches the ground


def rot(r):
    x, y, z = (a * U for a in r)
    sx, sy, sz, cx, cy, cz = math.sin(x), math.sin(y), math.sin(z), math.cos(x), math.cos(y), math.cos(z)
    return (cz * cy, -sz * cy, sy, sz * cx + cz * sy * sx, cz * cx - sz * sy * sx, -cy * sx, sz * sx - cz * sy * cx, cz * sx + sz * sy * cx, cy * cx)


def mul(a, b): return tuple(sum(a[i * 3 + k] * b[k * 3 + j] for k in range(3)) for i in range(3) for j in range(3))
def ap(m, v): return tuple(m[i] * v[0] + m[i + 1] * v[1] + m[i + 2] * v[2] for i in (0, 3, 6))


def clip(b, o, n):
    def g():
        nonlocal o
        o += 2
        return struct.unpack_from("<h", b, o - 2)[0]
    u = lambda: struct.unpack_from("<H", b, o)[0]
    h = g()
    N, r, l, loops, sounds, tex, at, cnt = h & 32767, [None], [None], [], [], [], False, 0
    P = [[0] * 6 for _ in range(n)]
    for i in range(1, n):
        if h & 32768: o += 6
        P[i] = [g() for _ in range(6)]
    mo = {}
    for f in range(1, N + 1):
        if f > 1:
            for (i, k), m in mo.items():
                x = m[0]
                if m[1]:
                    m[3] -= m[1]
                    if m[3] <= 0: m[3] += m[2]; x += m[4]
                P[i][k] = (P[i][k] + x + 32768) % 65536 - 32768
        r.append([p[:3] for p in P]); l.append([p[3:] for p in P])
        while True:
            w = u(); op = w >> 12
            if op == 1: cnt, at = w & 255, True; o += 2; continue
            if w & 4095 != f: break
            o += 2
            if op == 0:
                while u() & 32768:
                    c, d = g(), g()
                    for k in range(9):
                        if c & 16384 >> k:
                            x = g()
                            if k < 3: continue
                            q = int(x / d); m = mo.setdefault((c & 63, k - 3), [0, 0, 0, 0, 1])
                            m[0], m[1] = q, abs(x) % d
                            if m[1]: m[2] = m[3] = d; m[4] = -1 if x < 0 else 1
            elif op == 2:
                s = g()
                if at: loops.append((s, f, cnt))
            elif op == 3: tex.append(f); o += 6
            elif op == 4: sounds.append((f, g() & 65535))
            else: raise ValueError(f"unknown instruction {op}")
    return dict(N=N, r=r, l=l, loops=loops, sounds=sounds, tex=tex)


def load(folder):
    names = os.listdir(folder)
    one = lambda end: open(os.path.join(folder, next(x for x in names if x.lower().endswith(end))), "rb").read()
    b, sk = one(".mmd"), one("skeleton.bin")
    n, (tmd, base) = len(sk) // 2, struct.unpack_from("<II", b)
    objects, V = struct.unpack_from("<I", b, tmd + 8)[0], []
    for i in range(n):
        q, pts = sk[i * 2], []
        if q != 255 and q < objects:
            a, c = struct.unpack_from("<II", b, tmd + 12 + q * 28)
            pts = [struct.unpack_from("<3h", b, tmd + 12 + a + k * 8) for k in range(c)]
        V.append(list(dict.fromkeys(pts)))
    off, cnt = [], 64
    while len(off) < cnt:
        x = struct.unpack_from("<I", b, base + len(off) * 4)[0]; off.append(x)
        if x: cnt = min(cnt, x // 4)
    return dict(n=n, V=V, par=[0 if sk[i * 2 + 1] == 255 else sk[i * 2 + 1] for i in range(n)], clips={i: clip(b, base + x, n) for i, x in enumerate(off) if x})


def points(M, c, f):
    """every point of the model in the world: (bone, x, y, z), with the way the Digimon has gone"""
    W, out, go = [((1, 0, 0, 0, 1, 0, 0, 0, 1), (0, 0, 0))], [], c["l"][f][0]
    for b in range(1, M["n"]):
        R, t = W[M["par"][b]]; d = ap(R, c["l"][f][b])
        W.append((mul(R, rot(c["r"][f][b])), (t[0] + d[0], t[1] + d[1], t[2] + d[2])))
        R, t = W[b]
        for v in M["V"][b]:
            q = ap(R, v); out.append((b, q[0] + t[0] + go[0], q[1] + t[1] + go[1], q[2] + t[2] + go[2]))
    return out


def measure(M, k, bones=()):
    c, rest = M["clips"][k], M["clips"][0]
    P = [None] + [points(M, c, f) for f in range(1, c["N"] + 1)]
    mine = lambda p: not bones or p[0] in bones
    low = [max(p[2] for p in q if mine(p)) for q in P[1:]]
    slide, step = [], []
    for a, b in zip(P[1:], P[2:]):
        on = [(y[1] - x[1], y[3] - x[3]) for x, y in zip(a, b) if mine(x) and x[2] > NEAR and y[2] > NEAR]
        slide.append(math.hypot(*(sum(v) / len(on) for v in zip(*on))) if on else None)
        step.append(max(math.dist(x[1:], y[1:]) for x, y in zip(a, b)))
    loop = 0
    for s, e, _ in c["loops"]:
        if e <= c["N"]:
            g = [c["l"][e][0][i] - c["l"][s][0][i] for i in range(3)]
            loop = max(loop, max(math.dist(x[1:], [y[i + 1] - g[i] for i in range(3)]) for x, y in zip(P[s], P[e])))
    gap = max(((math.dist(c["l"][f][b], rest["l"][1][b]), b, f) for f in range(1, c["N"] + 1) for b in range(2, M["n"])), default=(0, 0, 0))
    return dict(N=c["N"], go=round(c["l"][c["N"]][0][2]), slide=round(sum(x or 0 for x in slide)), sink=round(max(low)), up=round(-min(low)), loop=round(loop),
                step=round(max(step, default=0)), gap=f"{gap[0]:.0f}@{gap[1]}", _low=low, _slide=slide, _c=c)


def bend(M, k, b):
    c, home = M["clips"][k], rot(M["clips"][0]["r"][1][b])
    out = []
    for f in range(1, c["N"] + 1):
        m = rot(c["r"][f][b])
        out.append((math.degrees(math.acos(max(-1, min(1, (sum(x * y for x, y in zip(m, home)) - 1) / 2)))), f))
    return "%d° at frame %d" % max(out)


COLUMNS = ["N", "go", "slide", "sink", "up", "loop", "step", "gap"]

if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("folder"); p.add_argument("--anim", type=int, nargs="+"); p.add_argument("--frames", action="store_true")
    p.add_argument("--against"); p.add_argument("--bones", type=int, nargs="+", default=[]); p.add_argument("--bend", type=int, nargs="+", default=[])
    a = p.parse_args()
    M, O = load(a.folder), load(a.against) if a.against else None
    print("N frames | go: way ahead (negative) | slide: sum of what touches the ground moving | sink: lowest point (>0 = below the ground)\n"
          "up: highest the lowest point gets | loop: jump at the loop | step: largest move of a point in a frame | gap: joint away from its place @bone")
    print("anim " + "".join(f"{x:>9}" for x in COLUMNS))
    for k in a.anim or M["clips"]:
        if k not in M["clips"]: print(f"{k:4}  not in the file: the game makes it from `body`"); continue
        c = M["clips"][k]; old = O and O["clips"].get(k)
        if O and old == c: continue
        m = measure(M, k, a.bones)
        if old:
            w = measure(O, k, a.bones); print(f"{k:4} " + "  ".join(f"{x} {w[x]}" + (f" -> {m[x]}" if w[x] != m[x] else "") for x in COLUMNS))
        else: print(f"{k:4} " + "".join(f"{m[x]:>9}" for x in COLUMNS))
        for b in a.bend: print(f"       bone {b}: turns {bend(M, k, b)}")
        if a.frames:
            print("       sounds " + " ".join(f"{f}:{s:x}" for f, s in c["sounds"]) + "  texture " + " ".join(map(str, c["tex"])))
            for f, y in enumerate(m["_low"], 1):
                s = m["_slide"][f - 1] if f <= len(m["_slide"]) else None
                print(f"       {f:3}  z {c['l'][f][0][2]:6}  lowest {y:6.0f}  slide {'-' if s is None else round(s)}")
