#!/usr/bin/env python3
"""Turns Chop Lab's fonts into letters the app can draw: assets.bin (pixels) and assets_gen.h (where each letter is).
usage: gen_assets.py <font folder> <out folder>      Needs fonttools, brotli and Pillow"""
import io, os, sys
from fontTools.ttLib import TTFont
from PIL import Image, ImageDraw, ImageFont
WEB, OUT = sys.argv[1:3]
CHARS = [chr(c) for c in range(32, 127)] + list('·–−×…°')
G, B, S = 'space-grotesk-latin-700-normal', 'inter-latin-700-normal', 'inter-latin-600-normal'
FONTS = {'Huge': (G, 34), 'Title': (G, 19), 'Name': (G, 15), 'Big': (G, 18), 'Bold': (B, 13), 'Text': (B, 12), 'Tiny': (S, 11)}
px = bytearray(); g = []; f = []
for name, (file, size) in FONTS.items():
    b = io.BytesIO(); t = TTFont(os.path.join(WEB, file + '.woff2')); t.flavor = None; cmap = t.getBestCmap(); t.save(b); b.seek(0); font = ImageFont.truetype(b, size); asc, desc = font.getmetrics(); cap = -font.getbbox('H', anchor='ls')[1]
    f.append(f'{{{len(g)}, {asc}, {cap}}}')
    for ch in CHARS:
        c = ch if ord(ch) in cmap else {'−': '-', '–': '-', '·': '.', '×': 'x', '…': '.', '°': ' '}.get(ch, ' ')
        l, top, r, bot = font.getbbox(c); w, h = max(1, r - l), max(1, bot - top); im = Image.new('L', (w, h)); ImageDraw.Draw(im).text((-l, -top), c, font=font, fill=255)
        g.append(f'{{{len(px)},{l},{top},{w},{h},{round(font.getlength(c) * 64)}}}'); px += im.tobytes()
open(os.path.join(OUT, 'assets.bin'), 'wb').write(px)
with open(os.path.join(OUT, 'assets_gen.h'), 'w') as o:
    o.write('// Made by tools/gen_assets.py\n#pragma once\nstruct Glyph { unsigned off; short l, t, w, h; int adv; };\nstruct Font { int first, ascent, cap; };\n')
    o.write('enum { ' + ', '.join('k' + n for n in FONTS) + ' };\nstatic const Font kFonts[] = {' + ', '.join(f) + '};\nstatic const unsigned kChars[] = {' + ','.join(str(ord(c)) for c in CHARS) + '};\n')
    o.write('static const Glyph kGlyphs[] = {' + ','.join(g) + '};\n')
print(len(g), 'letters,', len(px), 'bytes')
