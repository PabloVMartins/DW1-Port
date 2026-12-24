#!/usr/bin/env python3
"""Makes assets/logo.pal256, the banner of the launcher, from installer/art/icon-art.png (needs Pillow; run it only when
the art changes). Format: 256 colours (R, G, B) and 400x224 palette indexes."""
import os
from PIL import Image
root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
a = Image.open(os.path.join(root, 'installer', 'art', 'icon-art.png')).convert('RGB')
W, H = a.size
y = int(H * 0.03)
b = a.crop((0, y, W, y + W * 224 // 400)).resize((400, 224), Image.LANCZOS).quantize(256, method=Image.MEDIANCUT, dither=Image.FLOYDSTEINBERG)
pal = bytes(b.getpalette()[:768]).ljust(768, b'\0')
open(os.path.join(root, 'assets', 'logo.pal256'), 'wb').write(pal + b.tobytes())
