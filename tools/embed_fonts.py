#!/usr/bin/env python3
"""Gera um .c com as fontes de assets/fonts como arrays (uso: embed_fonts.py <saida.c>)."""
import os, sys
root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'assets', 'fonts')
fonts = [('dw_font_regular', 'Poppins-Regular.ttf'), ('dw_font_medium', 'Poppins-Medium.ttf'),
         ('dw_font_bold', 'Poppins-Bold.ttf'), ('dw_font_logo', 'ArchivoBlack-Regular.ttf')]
with open(sys.argv[1], 'w') as out:
    out.write('/* GERADO por tools/embed_fonts.py (fontes SIL OFL, ver assets/fonts) */\n')
    for name, fn in fonts:
        data = open(os.path.join(root, fn), 'rb').read()
        out.write('const unsigned char %s[%d] = {\n' % (name, len(data)))
        for i in range(0, len(data), 24):
            out.write(','.join(str(b) for b in data[i:i + 24]) + ',\n')
        out.write('};\n')
