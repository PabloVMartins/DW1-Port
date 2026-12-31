#!/usr/bin/env python3
"""Makes installer/DigimonWorld.ico, the icon of the game and of the installer, from installer/art/icon-art.png (needs Pillow; run it
only when the art changes). The large sizes show the whole art; the small ones, only the characters, as the name could not be read."""
import io, os, struct
from PIL import Image
root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'installer')
a = Image.open(os.path.join(root, 'art', 'icon-art.png')).convert('RGBA')
whole, near = a.crop((32, 24, 1000, 992)), a.crop((170, 45, 865, 740))
files = []
for s in (256, 128, 64, 48, 32, 24, 16):
    f = io.BytesIO()
    (whole if s >= 128 else near).resize((s, s), Image.LANCZOS).save(f, 'ICO' if s < 256 else 'PNG', **({'sizes': [(s, s)], 'bitmap_format': 'bmp'} if s < 256 else {}))
    files.append((s, f.getvalue() if s == 256 else f.getvalue()[22:]))   # without the header of the one-image .ico
pos = 6 + 16 * len(files)
with open(os.path.join(root, 'DigimonWorld.ico'), 'wb') as out:
    out.write(struct.pack('<HHH', 0, 1, len(files)))
    for s, d in files:
        out.write(struct.pack('<BBBBHHII', s & 255, s & 255, 0, 0, 1, 32, len(d), pos))
        pos += len(d)
    for s, d in files:
        out.write(d)
