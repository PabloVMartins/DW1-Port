#!/usr/bin/env python3
"""Makes assets/title*.pal256, the first two screens of the Ascension and Custom modes, from installer/art/title-art.webp and
menu-art.webp (needs Pillow; run it only when the art changes). Format: 640 rows, in strips of 32: 256 colours (R, G, B)
of the strip, then its palette indexes (one palette for the whole picture is not enough for the logo).
The art is wider than the screen: 1136 columns are 16:9 and 853 are 4:3."""
import os
from PIL import Image, ImageDraw, ImageFilter
root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
H, STRIP, WIDE, NARROW = 640, 32, 1136, 853

def art(name):
    return Image.open(os.path.join(root, 'installer', 'art', name)).convert('RGB')

def save(img, name):
    out = b''
    for y in range(0, H, STRIP):
        b = img.crop((0, y, img.width, y + STRIP)).quantize(256, method=Image.MEDIANCUT, kmeans=4, dither=Image.FLOYDSTEINBERG)
        out += bytes(b.getpalette()[:768]).ljust(768, b'\0') + b.tobytes()
    open(os.path.join(root, 'assets', name), 'wb').write(out)

# first screen: a little smaller, so that "press start" fits below the copyright line. 4:3 shows its middle
a = art('title-art.webp')
k = 0.925
a = a.resize((round(a.width * k), round(H * k)), Image.LANCZOS)
fade = Image.new('L', a.size, 255)
d = ImageDraw.Draw(fade)
for i in range(24):
    d.line((0, a.height - 1 - i, a.width, a.height - 1 - i), fill=i * 255 // 24)
title = Image.new('RGB', (WIDE, H))
title.paste(a, (WIDE // 2 - round(743 * k), 0), fade)     # 743: middle of the logo
save(title, 'title.pal256')

# menu: in 16:9 the right side of the art has both the city and the logo
m = art('menu-art.webp')
save(m.crop((m.width - WIDE, 0, m.width, H)), 'title_menu.pal256')

# in 4:3 they do not fit: the logo moves to the left
outline = [(178, 138), (357, 138), (347, 183), (383, 183), (383, 106), (942, 106), (964, 130), (964, 183), (990, 183), (990, 138),
           (1062, 138), (1086, 168), (1080, 138), (1216, 138), (1164, 190), (1212, 368), (1126, 336), (1126, 362), (1086, 334), (262, 334), (104, 366), (232, 190)]
mask = Image.new('L', (m.width * 3, H * 3), 0)
ImageDraw.Draw(mask).polygon([(1060 * 3 + x, 500 * 3 + y) for x, y in outline], fill=255)
mask = mask.resize(m.size, Image.LANCZOS)
x0, shift = 340, 284
clean = m.copy()
clean.paste((0, 0, 0), (0, 0), mask.filter(ImageFilter.MaxFilter(9)))
clean.paste(m, (-shift, 0), mask)
save(clean.crop((x0, 0, x0 + NARROW, H)), 'title_menu_43.pal256')
