#!/usr/bin/env python3
"""Icone proprio do port: um ovo pintado rachando, com brilho verde-agua, sobre um
fundo escuro com elos de corrente -- cores e clima da capa, desenho original.
uso: python3 tools/icone.py saida.ico [previa.png]"""
import math, sys, io
import cairocffi as cairo
from PIL import Image

def desenha(S):
    surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, S, S)
    c = cairo.Context(surf)
    c.scale(S / 256.0, S / 256.0)
    # fundo: quadrado arredondado escuro, verde-petroleo no centro
    r = 44
    c.new_path()
    c.arc(256 - r, r, r, -math.pi / 2, 0); c.arc(256 - r, 256 - r, r, 0, math.pi / 2)
    c.arc(r, 256 - r, r, math.pi / 2, math.pi); c.arc(r, r, r, math.pi, 3 * math.pi / 2); c.close_path()
    g = cairo.RadialGradient(128, 118, 10, 128, 128, 190)
    g.add_color_stop_rgb(0, 0.10, 0.32, 0.30); g.add_color_stop_rgb(0.55, 0.05, 0.12, 0.13); g.add_color_stop_rgb(1, 0.02, 0.04, 0.05)
    c.set_source(g); c.fill_preserve()
    c.save(); c.clip()
    # elos de corrente na diagonal, discretos
    c.set_line_width(7)
    for k in range(-3, 6):
        cx, cy = -10 + k * 38, 250 - k * 38
        for side in (0, 1):
            c.save(); c.translate(cx + side * 19, cy - side * 19); c.rotate(-math.pi / 4 + side * math.pi / 2)
            c.scale(1, 0.55); c.arc(0, 0, 15, 0, 2 * math.pi); c.restore()
            c.set_source_rgba(0.55, 0.62, 0.66, 0.22); c.stroke()
    c.restore()
    # brilho atras do ovo
    g = cairo.RadialGradient(128, 136, 20, 128, 136, 118)
    g.add_color_stop_rgba(0, 0.30, 0.95, 0.80, 0.55); g.add_color_stop_rgba(1, 0.30, 0.95, 0.80, 0)
    c.set_source(g); c.arc(128, 136, 118, 0, 2 * math.pi); c.fill()
    # ovo
    def ovo():
        c.new_path(); c.save(); c.translate(128, 140); c.scale(1, 1)
        c.move_to(0, -96)
        c.curve_to(52, -96, 74, -10, 74, 26)
        c.curve_to(74, 72, 40, 92, 0, 92)
        c.curve_to(-40, 92, -74, 72, -74, 26)
        c.curve_to(-74, -10, -52, -96, 0, -96)
        c.close_path(); c.restore()
    ovo()
    g = cairo.LinearGradient(70, 50, 190, 230)
    g.add_color_stop_rgb(0, 1.0, 0.98, 0.90); g.add_color_stop_rgb(0.6, 0.93, 0.88, 0.74); g.add_color_stop_rgb(1, 0.72, 0.64, 0.50)
    c.set_source(g); c.fill_preserve()
    c.save(); c.clip()
    # pintas: laranja e verde-agua
    for (x, y, rr, col) in [(96, 92, 15, (0.97, 0.50, 0.15)), (158, 120, 19, (0.16, 0.72, 0.62)), (110, 172, 22, (0.16, 0.72, 0.62)),
                            (170, 192, 13, (0.97, 0.50, 0.15)), (140, 70, 9, (0.95, 0.80, 0.20)), (78, 140, 10, (0.95, 0.80, 0.20))]:
        c.arc(x, y, rr, 0, 2 * math.pi); c.set_source_rgb(*col); c.fill()
        c.arc(x - rr * 0.3, y - rr * 0.3, rr * 0.35, 0, 2 * math.pi); c.set_source_rgba(1, 1, 1, 0.35); c.fill()
    # sombra lateral
    g = cairo.LinearGradient(54, 0, 202, 0)
    g.add_color_stop_rgba(0, 0, 0, 0, 0); g.add_color_stop_rgba(0.7, 0, 0, 0, 0); g.add_color_stop_rgba(1, 0, 0.05, 0.05, 0.35)
    c.set_source(g); c.paint()
    c.restore()
    ovo(); c.set_line_width(5); c.set_source_rgb(0.10, 0.14, 0.14); c.stroke()
    # rachadura brilhando
    ovo(); c.save(); c.clip()
    pts = [(62, 118), (84, 106), (98, 124), (118, 100), (134, 122), (152, 98), (170, 116), (194, 104)]
    for w, col in [(13, (0.30, 1.0, 0.85, 0.35)), (7, (0.55, 1.0, 0.92, 0.9)), (3, (1, 1, 1, 1))]:
        c.new_path(); c.move_to(*pts[0])
        for p in pts[1:]: c.line_to(*p)
        c.set_line_width(w); c.set_line_join(cairo.LINE_JOIN_ROUND); c.set_line_cap(cairo.LINE_CAP_ROUND)
        c.set_source_rgba(*col); c.stroke()
    c.restore()
    # brilho no alto do ovo
    c.save(); c.translate(100, 66); c.rotate(-0.5); c.scale(1, 0.55); c.arc(0, 0, 18, 0, 2 * math.pi); c.restore()
    c.set_source_rgba(1, 1, 1, 0.55); c.fill()
    buf = io.BytesIO(); surf.write_to_png(buf); buf.seek(0)
    return Image.open(buf).convert('RGBA')

if __name__ == '__main__':
    out = sys.argv[1]
    big = desenha(256)
    big.save(out, format='ICO', sizes=[(256, 256), (128, 128), (64, 64), (48, 48), (32, 32), (24, 24), (16, 16)],
             append_images=[desenha(s) for s in (128, 64, 48, 32, 24, 16)])
    if len(sys.argv) > 2:
        prev = Image.new('RGBA', (256 + 128 + 64 + 48 + 32 + 16 + 60, 256), (240, 240, 240, 255))
        x = 0
        for s in (256, 128, 64, 48, 32, 16):
            prev.alpha_composite(desenha(s), (x, 0)); x += s + 10
        prev.save(sys.argv[2])
