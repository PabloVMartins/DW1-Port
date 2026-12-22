#!/usr/bin/env python3
"""Builds the translated label patch (translations/<lang>/labels_<lang>.txt).

Some labels of the game are pictures inside textures (PROFILE, NAME, ITEM, ...). This tool reads the
original textures from files extracted from YOUR disc (tools/dwextract.c), redraws each label with
a small pixel font and writes only the new palette indexes (never the original picture). The game
applies the patch after it uploads the texture (src/platform/label_patch.c).

usage: make_labels.py <folder with the extracted TIMs> <labels.json> <out.txt> [preview.png]
"""
import json, struct, sys, zlib

# ---------------------------------------------------------------- font (3x5, proportional)
F = {
 'A': ["111","101","111","101","101"], 'B': ["110","101","110","101","110"],
 'C': ["111","100","100","100","111"], 'D': ["110","101","101","101","110"],
 'E': ["111","100","111","100","111"], 'F': ["111","100","111","100","100"],
 'G': ["111","100","101","101","111"], 'H': ["101","101","111","101","101"],
 'I': ["111","010","010","010","111"], 'J': ["001","001","001","101","111"],
 'K': ["101","101","110","101","101"], 'L': ["100","100","100","100","111"],
 'M': ["101","111","111","101","101"], 'N': ["111","101","101","101","101"],
 'O': ["111","101","101","101","111"], 'P': ["111","101","111","100","100"],
 'Q': ["111","101","101","111","001"], 'R': ["111","101","111","110","101"],
 'S': ["111","100","111","001","111"], 'T': ["111","010","010","010","010"],
 'U': ["101","101","101","101","111"], 'V': ["101","101","101","101","010"],
 'W': ["101","101","111","111","101"], 'X': ["101","101","010","101","101"],
 'Y': ["101","101","111","010","010"], 'Z': ["111","001","010","100","111"],
 '.': ["0","0","0","0","1"], ' ': ["00","00","00","00","00"],
}
NARROW = {'I': ["1","1","1","1","1"], 'M': ["1001","1111","1111","1001","1001"], 'N': ["110","101","101","101","101"]}   # 1-px wide I for the proportional styles

# mixed-case 2 px stroke font of the title screen label: (top row, rows)
TITLE_FONT = {
 'A': (0, [".####..", ".##.##.", ".##.##.", "##...##", "##...##", "#######", "##...##", "##...##", "##...##"]),
 'S': (0, [".#####.", "##...##", "##.....", "##.....", ".#####.", ".....##", ".....##", "##...##", ".#####."]),
 'e': (2, [".####.", "##..##", "######", "##....", "##....", "##..##", ".####."]),
 'r': (2, ["##.###", "#####.", "###...", "##....", "##....", "##....", "##...."]),
 't': (1, [".##..", ".##..", "#####", ".##..", ".##..", ".##..", ".##..", "..###"]),
 'a': (2, [".####.", "....##", ".#####", "##..##", "##..##", "##..##", ".#####"]),
 'p': (2, ["#####.", "##..##", "##..##", "##..##", "##..##", "##..##", "#####.", "##...."]),
 ' ': (0, ["....", "....", "....", "....", "....", "....", "....", "....", "...."]),
}
ROWMAP = {9: [0,1,1,2,2,3,3,4,4], 5: [0,1,2,3,4], 6: [0,1,2,2,3,4], 7: [0,1,1,2,3,3,4], 8: [0,1,1,2,2,3,3,4]}


# ---------------------------------------------------------------- bevel font (LIFE box): 4 px strokes, 19 rows
def _bevel_mask(ch):
    """-> list of 19 sets of x (the filled columns of each row) for the letters of the lives box"""
    R = 19; rows = [set() for _ in range(R)]
    if ch == 'I':
        for r in range(R): rows[r] |= set(range(0, 4))
    elif ch == 'V':
        for r in range(R):
            d = round(5 * r / (R - 1))
            rows[r] |= set(range(d, d + 4)) | set(range(11 - d, 15 - d))
    elif ch == 'A':
        for r in range(R):
            d = round(5 * r / (R - 1))
            rows[r] |= set(range(5 - d, 9 - d)) | set(range(6 + d, 10 + d))
            if 10 <= r <= 13: rows[r] |= set(range(0, 15))
    elif ch == 'D':
        xe = [11, 13] + [14] * 15 + [13, 11]
        for r in range(R):
            rows[r] = set(range(0, xe[r]))
            if 4 <= r <= 14:
                hole = range(4, xe[r] - 4 if 5 <= r <= 13 else xe[r] - 5)
                rows[r] -= set(hole)
    return rows

def bevel_cells(text, gap=3):
    """-> {(x, y): 'l' light | 'd' dark} of the word, width"""
    out = {}; x = 0
    for ch in text:
        m = _bevel_mask(ch); w = max(max(r) for r in m if r) + 1
        for y, row in enumerate(m):
            for cx in row:
                dark = (cx - 2) not in row or (y + 2 >= len(m)) or (cx not in m[y + 2])
                out[(x + cx, y)] = 'd' if dark else 'l'
        x += w + gap
    return out, x - gap

def glyph(ch, rows, narrow=False, bold=False):
    g = NARROW[ch] if (narrow and ch in NARROW) else F[ch]
    out = [[1 if c == '1' else 0 for c in g[r]] for r in ROWMAP[rows]]
    if bold and len(out[0]) == 3:      # 3 -> 5 columns: 2 px vertical strokes at the sides
        out = [[r[0], r[0], r[1], r[2], r[2]] for r in out]
    return out

def text_cells(text, rows, pitch=None, narrow=False, bold=False):
    """-> set of (x, y) of the text pixels, width. pitch None = proportional with 1 px gap."""
    cells = set(); x = 0
    for ch in text:
        g = glyph(ch, rows, narrow, bold); w = len(g[0])
        for y, row in enumerate(g):
            for i, v in enumerate(row):
                if v: cells.add((x + i, y))
        x += pitch if pitch else w + 1
    width = (max(c[0] for c in cells) + 1) if cells else 0
    return cells, width

# ---------------------------------------------------------------- TIM
def read_tim(path):
    d = open(path, 'rb').read()
    flag = struct.unpack_from('<I', d, 4)[0]; p = 8
    bpp = {0: 4, 1: 8}[flag & 3]
    clut = [0] * 16
    if flag & 8:
        bl = struct.unpack_from('<I', d, p)[0]
        clut = list(struct.unpack_from('<16H', d, p + 12)); p += bl
    bl, x, y, w, h = struct.unpack_from('<IHHHH', d, p)
    px = d[p+12:p+bl]
    if bpp == 4:
        W = w * 4; a = [[0]*W for _ in range(h)]
        for yy in range(h):
            for xx in range(w*2):
                b = px[yy*w*2+xx]; a[yy][xx*2] = b & 15; a[yy][xx*2+1] = b >> 4
    else:
        W = w * 2; a = [[px[yy*W+xx] for xx in range(W)] for yy in range(h)]
    return a, x, y, clut, bpp

def crc_of(a, x0, y0, w, h):
    return zlib.crc32(bytes(a[y0+j][x0+i] for j in range(h) for i in range(w))) & 0xFFFFFFFF

def render(spec, a):
    """returns (x0, y0, w, h, new[h][w] with None = keep)"""
    wx0, wy0, wx1, wy1 = spec['window']
    bg = spec['bg']
    def bgat(y): return a[y][spec['bgcol']] if bg == 'row' else bg
    pts = [(x, y) for y in range(wy0, wy1) for x in range(wx0, wx1) if a[y][x] != bgat(y)]
    if not pts: raise SystemExit("%s: no pixels in the window" % spec['name'])
    bx0 = min(p[0] for p in pts); bx1 = max(p[0] for p in pts) + 1
    by0 = min(p[1] for p in pts); by1 = max(p[1] for p in pts) + 1
    if spec.get('usebox'): bx0, by0, bx1, by1 = wx0, by0, wx1, by1
    xoff = spec.get('xoff', 0)
    ext = spec.get('extend', 0)       # extra columns to the right that keep the original pixels unless text lands there
    W0 = bx1 - bx0
    bx1 += ext
    W, H = bx1 - bx0, by1 - by0
    print("  %-16s box x%d..%d y%d..%d (%dx%d)" % (spec["name"], bx0, bx1-1, by0, by1-1, W, H))
    out = {}   # (x, y) -> index, relative to the box
    for y in range(H):
        for x in range(W): out[(x, y)] = bgat(by0 + y) if x < W0 else a[by0 + y][bx0 + x]
    style = spec['style']; text = spec['text'] if style == 'title' else spec['text'].upper()
    if style == 'tiny':
        rows = spec.get('rows', 5)
        cells, w = text_cells(text, rows, None, not spec.get('bold'), spec.get('bold', False))
        if w > W: raise SystemExit("%s: '%s' is %d px wide, only %d available" % (spec['name'], text, w, W))
        ax = (W - w) // 2 if spec.get('align') == 'center' else 0
        for (x, y) in cells:
            if y < H: out[(x + ax, y)] = spec['fg']
    elif style == 'title':
        gap = spec.get('gap', 2); cells = set(); x = 0
        for ch in spec['text']:
            top, g = TITLE_FONT[ch]
            for gy, row in enumerate(g):
                for gx, c in enumerate(row):
                    if c == '#': cells.add((x + gx, top + gy))
            x += len(g[0]) + gap
        w = max(c[0] for c in cells) + 1
        if w > W: raise SystemExit("%s: '%s' is %d px wide, only %d available" % (spec['name'], spec['text'], w, W))
        ax = (W - w) // 2
        for (cx, cy) in cells:
            if cy < H: out[(cx + ax, cy)] = spec['fg']
    elif style == 'outline':
        inner = H - 2
        fill = set(); n = len(text)
        best = None
        for pitch in ((6, 5, 4) if not spec.get('bold') else (6,)):
            cells, w = text_cells(text, inner, pitch, False, spec.get('bold', False))
            if w + 2 + xoff <= W: best = (pitch, cells, w); break
        if not best: raise SystemExit("%s: '%s' does not fit in %d px" % (spec['name'], text, W))
        pitch, cells, w = best
        for (x, y) in cells: fill.add((x + 1 + xoff, y + 1))
        edge = set()
        for (x, y) in fill:
            for dx in (-1, 0, 1):
                for dy in (-1, 0, 1):
                    q = (x + dx, y + dy)
                    if q not in fill: edge.add(q)
        for q in edge:
            if 0 <= q[0] < W and 0 <= q[1] < H: out[q] = spec['edge']
        for q in fill: out[q] = spec['fill']
    elif style == 'shadow':      # fg + shadow at (+1,+1)
        inner = H - 1
        cells, w = text_cells(text, inner, spec.get('pitch', 4), False, spec.get('bold', False))
        if w + 1 + xoff > W: raise SystemExit("%s: '%s' does not fit in %d px" % (spec['name'], text, W))
        for (x, y) in cells:
            if x + 1 + xoff < W and y + 1 < H: out[(x + 1 + xoff, y + 1)] = spec['shadow']
        for (x, y) in cells: out[(x + xoff, y)] = spec['fg']
    elif style == 'bevel':       # big letters with a light face and a dark left/bottom edge (lives box)
        cells, w = bevel_cells(text, spec.get('gap', 3))
        if w > W: raise SystemExit("%s: '%s' is %d px wide, only %d available" % (spec['name'], text, w, W))
        ax = (W - w) // 2 + spec.get('xoff', 0)
        for (x, y), k in cells.items():
            if 0 <= y < H and 0 <= x + ax < W: out[(x + ax, y)] = spec['fg'] if k == 'l' else spec['dk']
    elif style == 'hilite':      # fg dark, highlight at (-1,-1), proportional
        inner = H - 1
        cells, w = text_cells(text, inner, None, True)
        if w + 1 > W: raise SystemExit("%s: '%s' is %d px wide, only %d available" % (spec['name'], text, w + 1, W))
        for (x, y) in cells: out[(x + 1, y + 1)] = spec['fg']      # shadow, down-right
        for (x, y) in cells: out[(x, y)] = spec['hl']              # letter body
    else:
        raise SystemExit("unknown style " + style)
    new = [[None]*W for _ in range(H)]
    for y in range(H):
        for x in range(W):
            v = out[(x, y)]
            if v != a[by0 + y][bx0 + x]: new[y][x] = v
    return bx0, by0, W, H, new

def main():
    src, cfg_path, out_path = sys.argv[1:4]
    cfg = json.load(open(cfg_path))
    lines = ["# Translated labels (palette indexes only). Generated by tools/make_labels.py\n"]
    tims = {}; pre = {}
    for spec in cfg['labels']:
        f = spec['file']
        if f not in tims: tims[f] = read_tim(src + '/' + f)
        a, vx, vy, _, bpp = tims[f]
        bx, by, w, h, new = render(spec, a)
        X = vx * (16 // bpp) + bx; Y = vy + by
        crc = crc_of(a, bx, by, w, h)
        lines.append("\n# %s: %s -> %s\n@%s %d %d %d %d %08x\n" % (spec['name'], spec.get('orig', ''), spec['text'], '' if bpp == 4 else '8', X, Y, w, h, crc))
        for row in new:
            lines.append(''.join(('.' * (bpp // 4)) if v is None else ('%0*x' % (bpp // 4, v)) for v in row) + "\n")
        pre.setdefault(f, []).append((bx, by, w, h, new))
    open(out_path, 'w', newline='\n').write(''.join(lines))
    print("wrote %s (%d labels)" % (out_path, len(cfg['labels'])))
    if len(sys.argv) > 4:
        from PIL import Image
        sc = 6; imgs = []
        for f, lst in pre.items():
            a = [r[:] for r in tims[f][0]]
            for (bx, by, w, h, new) in lst:
                for y in range(h):
                    for x in range(w):
                        if new[y][x] is not None: a[by+y][bx+x] = new[y][x]
            pal = tims[f][3] if tims[f][4] == 4 else [(((i >> 3) << 10) | ((i >> 3) << 5) | (i >> 3)) or 1 for i in range(256)]
            H = len(a); W = len(a[0]); im = Image.new('RGB', (W, H))
            for y in range(H):
                for x in range(W):
                    v = pal[a[y][x]]; im.putpixel((x, y), (60, 70, 90) if v == 0 else ((v & 31) << 3, ((v >> 5) & 31) << 3, ((v >> 10) & 31) << 3))
            imgs.append(im)
        tot = Image.new('RGB', (max(i.size[0] for i in imgs) * sc, sum(i.size[1] * sc + 8 for i in imgs)), (60, 70, 90)); y = 0
        for i in imgs:
            tot.paste(i.resize((i.size[0]*sc, i.size[1]*sc), Image.NEAREST), (0, y)); y += i.size[1]*sc + 8
        tot.save(sys.argv[4])
main()
