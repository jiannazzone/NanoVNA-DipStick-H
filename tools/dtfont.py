#!/usr/bin/env python3
"""Convert Atkinson Hyperlegible (OFL) into compact anti-aliased (4-bit) bitmap
fonts for the Dude Tested NanoVNA firmware.

Output: dt_fonts.c / dt_fonts.h  (C tables used by vna_modules/dt_gfx.c)

Character codes: 0x20..0x7E ASCII, plus
  0x7F  Ohm sign   (from DejaVu Sans, Atkinson has none)
  0x80  middle dot
  0x81  minus sign
  0x84  star, for ratings (from DejaVu Sans)
  0x82  degree
  0x83  en dash
The converted bitmaps are a modified version of the fonts, so per the
SIL Open Font License they are not called "Atkinson Hyperlegible".
"""
import sys
from PIL import Image, ImageDraw, ImageFont

import os
# Atkinson Hyperlegible TTFs: set ATK_DIR, or put them in ./fontwork
_ATK_DIR = os.environ.get('ATK_DIR', 'fontwork')
ATK = {400: os.path.join(_ATK_DIR, 'atkinson-400.ttf'), 700: os.path.join(_ATK_DIR, 'atkinson-700.ttf')}
# DejaVu Sans TTFs: set DEJAVU_DIR, or the usual Linux location
_DJV_DIR = os.environ.get('DEJAVU_DIR', '/usr/share/fonts/truetype/dejavu')
DEJAVU = {400: os.path.join(_DJV_DIR, 'DejaVuSans.ttf'), 700: os.path.join(_DJV_DIR, 'DejaVuSans-Bold.ttf')}
EXTRA = {0x7F: ('Ω', 'dejavu'), 0x80: ('·', 'atk'), 0x81: ('−', 'atk'), 0x82: ('°', 'atk'), 0x83: ('–', 'atk'), 0x84: ('★', 'dejavu')}
ASCII = ''.join(chr(c) for c in range(0x20, 0x7F))

# name, weight, pixel size (CSS font-size at 1x), charset
TITLE = ' %-.0123456789:ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz'
# name, weight, pixel size (CSS font-size at 1x), charset, run-length encoded
FONTS = [
    ('dt_font_huge',  700, 70, ' -.0123456789HI', True),   # SWR readout
    ('dt_font_title', 700, 28, TITLE, True),
    ('dt_font_big',   700, 20, ASCII + '\x7f\x80\x81\x83', False),
    ('dt_font_body',  400, 13, ASCII + '\x7f\x80\x81\x82\x83', False),
    ('dt_font_bodyb', 700, 13, ' %+-./0123456789:<>ABCDEFGHIJKLMNOPQRSTUVWXYZkmz\x7f\x80\x81', False),
    ('dt_font_small', 400, 11, ASCII + '\x7f\x80\x81\x82\x83', False),
    ('dt_font_star16', 700, 16, '\x84', False),          # rating stars in lists
    ('dt_font_star24', 700, 24, '\x84', False),          # rating stars in Antenna Check
]

# The 2.8" NanoVNA-H (240 x 320 LCD; dt_gfx draws the 320 x 480 layout at 3/4
# across, 2/3 down): the display fonts a little over 2/3 size; the small and
# body text near the H4's own size (11 and 12 px), so it stays easy to read.
# Same names, so dt_fonts_240.c replaces dt_fonts.c in that build.
FONTS_240 = [
    ('dt_font_huge',  700, 47, ' -.0123456789HI', True),   # 2/3: clears the label above
    ('dt_font_title', 700, 20, TITLE, True),
    ('dt_font_big',   700, 15, ASCII + '\x7f\x80\x81\x83', False),
    ('dt_font_body',  400, 12, ASCII + '\x7f\x80\x81\x82\x83', False),
    ('dt_font_bodyb', 700, 11, ' %+-./0123456789:<>ABCDEFGHIJKLMNOPQRSTUVWXYZkmz\x7f\x80\x81', False),
    ('dt_font_small', 400, 11, ASCII + '\x7f\x80\x81\x82\x83', False),
    ('dt_font_star16', 700, 12, '\x84', False),
    ('dt_font_star24', 700, 17, '\x84', False),
]


def rle_encode(nibs):
    # byte = value << 4 | (run length - 1), runs of 1..16
    out, i = bytearray(), 0
    while i < len(nibs):
        v, n = nibs[i], 1
        while i + n < len(nibs) and nibs[i + n] == v and n < 16:
            n += 1
        out.append((v << 4) | (n - 1))
        i += n
    return out


def render_font(name, weight, size, charset, rle=False):
    atk = ImageFont.truetype(ATK[weight], size)
    dej = ImageFont.truetype(DEJAVU[weight], size)
    asc, desc = atk.getmetrics()
    codes = sorted(set(ord(c) for c in charset))
    first, last = codes[0], codes[-1]
    glyphs, data = [], bytearray()
    for code in range(first, last + 1):
        if code not in codes:
            glyphs.append((0, 0, 0, 0, 0, 0))
            continue
        if code in EXTRA:
            ch, src = EXTRA[code]
            font = dej if src == 'dejavu' else atk
        else:
            ch, font = chr(code), atk
        adv = int(round(font.getlength(ch)))
        bbox = font.getbbox(ch)              # relative to left / ascender-top origin
        if font is dej:                      # align DejaVu baseline to Atkinson's
            bbox_shift = asc - font.getmetrics()[0]
        else:
            bbox_shift = 0
        w, h = bbox[2] - bbox[0], bbox[3] - bbox[1]
        if ch == ' ' or w <= 0 or h <= 0:
            glyphs.append((len(data), 0, 0, 0, 0, adv))
            continue
        img = Image.new('L', (w, h), 0)
        ImageDraw.Draw(img).text((-bbox[0], -bbox[1]), ch, font=font, fill=255)
        px = img.load()
        nib = [min(15, int(px[x, y] * 15 / 255 + 0.5)) for y in range(h) for x in range(w)]
        off = len(data)
        if rle:
            data += rle_encode(nib)
        else:
            for i in range(0, len(nib), 2):
                a = nib[i]
                b = nib[i + 1] if i + 1 < len(nib) else 0
                data.append((a << 4) | b)
        glyphs.append((off, w, h, bbox[0], bbox[1] + bbox_shift, adv))
    return dict(name=name, first=first, last=last, glyphs=glyphs, data=data,
                height=asc + desc, ascent=asc, size=size, weight=weight, rle=rle)


def emit(fonts, cpath, hpath=None):
    h = ['// Generated by tools/dtfont.py from Atkinson Hyperlegible (SIL OFL 1.1,',
         '// Copyright 2020 Braille Institute of America) and DejaVu Sans (Ohm sign).',
         '// Converted bitmaps: not the original font, see OFL Reserved Font Name rules.',
         '#pragma once', '#include <stdint.h>', '',
         'typedef struct { uint16_t off; uint8_t w, h; int8_t xo, yo; uint8_t adv; } dt_glyph_t;',
         'typedef struct { const dt_glyph_t *g; const uint8_t *bits; uint8_t first, last, height, ascent, rle; } dt_font_t;', '']
    c = ['// Generated by tools/dtfont.py, do not edit. See dt_fonts.h for license notes.',
         '#include "dt_fonts.h"', '']
    total = 0
    for f in fonts:
        n = f['name']
        h.append(f'extern const dt_font_t {n};   // {f["weight"]} {f["size"]}px, line {f["height"]}')
        c.append(f'static const dt_glyph_t {n}_g[] = {{')
        for i, (off, w, hh, xo, yo, adv) in enumerate(f['glyphs']):
            code = f['first'] + i
            label = chr(code) if 0x20 < code < 0x7F and chr(code) not in '\\' else hex(code)
            c.append(f'  {{{off:5d},{w:3d},{hh:3d},{xo:3d},{yo:3d},{adv:3d}}}, // {label}')
        c.append('};')
        c.append(f'static const uint8_t {n}_b[{len(f["data"])}] = {{')
        d = f['data']
        for i in range(0, len(d), 24):
            c.append('  ' + ','.join(f'0x{b:02x}' for b in d[i:i + 24]) + ',')
        c.append('};')
        c.append(f'const dt_font_t {n} = {{{n}_g, {n}_b, 0x{f["first"]:02x}, 0x{f["last"]:02x}, {f["height"]}, {f["ascent"]}, {1 if f["rle"] else 0}}};')
        c.append('')
        size = len(d) + 7 * len(f['glyphs'])
        total += size
        print(f'{n:14s} {"rle" if f["rle"] else "raw"} {f["weight"]} {f["size"]:3d}px  glyphs {len(f["glyphs"]):3d}  {size/1024:6.1f} KB', file=sys.stderr)
    print(f'total {total/1024:.1f} KB', file=sys.stderr)
    open(cpath, 'w').write('\n'.join(c) + '\n')
    if hpath:
        open(hpath, 'w').write('\n'.join(h) + '\n')


if __name__ == '__main__':
    # dtfont.py [outdir]          dt_fonts.c and dt_fonts.h (the H4's 320 x 480)
    # dtfont.py --lcd240 [outdir] dt_fonts_240.c (the H's 240 x 320; same header)
    args = sys.argv[1:]
    lcd240 = '--lcd240' in args
    args = [a for a in args if a != '--lcd240']
    out = args[0] if args else '.'
    if lcd240:
        emit([render_font(*f) for f in FONTS_240], f'{out}/dt_fonts_240.c')
    else:
        emit([render_font(*f) for f in FONTS], f'{out}/dt_fonts.c', f'{out}/dt_fonts.h')
