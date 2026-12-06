"""Generate menu_font.h for the in-game menu (menu_draw.h): proportional glyph atlases at the sizes the menu uses,
two pre-drawn images (the sparkle's glow, the X logo) and the colour tables for HDR output.

The menu faces come from the fonts supplied in <fonts-dir>: Priceup.otf for the banner title, CologneSixty.ttf for
the rows/nav/footer/help, and DejaVuSans.ttf / DejaVuSans-Bold.ttf for the chevron, sparkle and stats overlay. The
icon column comes from Font Awesome 7 Free Solid. The font files are not part of this repository; supply your own
licensed copies. Glyphs are 4-bit coverage, each one cropped to its ink box with its offset from the pen (PIL's
'la' anchor: left, ascender) and its advance.

    python3 native/m3b3/gen_menu_font.py <fonts-dir> [Font Awesome 7 Free-Solid-900.otf]
"""
import math
import os
import sys

from PIL import Image, ImageDraw, ImageFilter, ImageFont

FONTS = sys.argv[1] if len(sys.argv) > 1 else '/usr/share/fonts/truetype/dejavu'
FA = sys.argv[2] if len(sys.argv) > 2 else os.path.join(FONTS, 'Font Awesome 7 Free-Solid-900.otf')
REG, BOLD = os.path.join(FONTS, 'DejaVuSans.ttf'), os.path.join(FONTS, 'DejaVuSans-Bold.ttf')
PRICE = os.path.join(FONTS, 'Priceup.otf')
COLOGNE = os.path.join(FONTS, 'CologneSixty.ttf')
for _p in (REG, BOLD, PRICE, COLOGNE, FA):
    if not os.path.exists(_p):
        sys.exit('missing font: ' + _p)
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'menu_font.h')

ASCII = ''.join(chr(c) for c in range(32, 127))
CAPS = ' ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789'
# Font Awesome 7 Free Solid, the Aera icon column (the MDI_* macros in menu_draw.h)
ICONS = ''.join(chr(cp) for cp in (
    0xE131, 0xE163, 0xE2CA, 0xF006, 0xF009, 0xF00E, 0xF013, 0xF031,
    0xF034, 0xF035, 0xF036, 0xF037, 0xF038, 0xF03A, 0xF03C, 0xF03E,
    0xF050, 0xF060, 0xF061, 0xF065, 0xF066, 0xF07D, 0xF07E, 0xF0D7,
    0xF0D8, 0xF0E2, 0xF0E7, 0xF135, 0xF13D, 0xF185, 0xF1C9, 0xF1DC,
    0xF1DE, 0xF1FB, 0xF20A, 0xF219, 0xF2ED, 0xF2F9, 0xF505, 0xF546,
    0xF547, 0xF548, 0xF550, 0xF591, 0xF5AD, 0xF5C3, 0xF5FD, 0xF62A,
    0xF641, 0xF72B, 0xF72E, 0xF7A4, 0xF7D9, 0xF83E, 0xF84C, 0xF850,
    0xF853, 0xF86D, 0xF8E5, 0x1F319, 0x1F326, 0x1F3A8, 0x1F441, 0x1F4A1,
    0x1F4A7, 0x1F5AA, 0x1F5C1, 0x1F5D6, 0xF149,
))
# (enum name, ttf, px, characters) - the order is the MF_* enum in the header
FACES = [
    ('MF_TITLE', PRICE, 86, CAPS),
    ('MF_SUB', COLOGNE, 30, CAPS + '-.·&'),
    ('MF_STAT', BOLD, 26, CAPS + '-./°%'),
    ('MF_ROW', COLOGNE, 42, ASCII + '’×·'),
    ('MF_ROWB', COLOGNE, 42, ASCII + '’×·'),
    ('MF_PILL', COLOGNE, 30, CAPS + '%×-.°'),
    ('MF_ICON', FA, 38, ICONS),
    ('MF_CHEV', BOLD, 56, '›'),
    ('MF_SPARK', REG, 92, '✦'),
    ('MF_HELP', COLOGNE, 30, ASCII + '’×·'),
    ('MF_FOOT', COLOGNE, 24, CAPS + '+@_-.○'),
]

glyphs, bits = [], bytearray()
fonts = []
for name, ttf, px, chars in FACES:
    font = ImageFont.truetype(ttf, px)
    first = len(glyphs)
    for ch in sorted(set(chars)):
        # draw with a margin, then crop to the ink (getbbox's horizontal extent is the advance box, not the ink)
        x0, y0, x1, y1 = font.getbbox(ch, anchor='la')
        pad = px // 2
        big_ = Image.new('L', (max(x1 - x0, 1) + 2 * pad, max(y1 - y0, 1) + 2 * pad), 0)
        ImageDraw.Draw(big_).text((pad - x0, pad - y0), ch, font=font, fill=255, anchor='la')
        ink = big_.point(lambda v: 255 if v >= 9 else 0).getbbox()  # coverage below 9/255 is 0 at 4 bits
        off = len(bits)
        w = h = 0
        if ink:
            img = big_.crop(ink)
            w, h = img.size
            x0, y0 = x0 - pad + ink[0], y0 - pad + ink[1]
            px4 = [min(15, (v + 8) // 17) for v in img.tobytes()]
            if len(px4) & 1:
                px4.append(0)
            bits += bytes(px4[i] | (px4[i + 1] << 4) for i in range(0, len(px4), 2))
        glyphs.append((ord(ch), w, h, x0, y0, font.getlength(ch), off))
    fonts.append((name, first, len(glyphs) - first, px))

# the sparkle's glow: the glyph blurred (radius 14), relative to the glyph's pen position
spark = ImageFont.truetype(REG, 92)
x0, y0, x1, y1 = spark.getbbox('✦', anchor='la')
M = 56
gl = Image.new('L', (x1 - x0 + 2 * M, y1 - y0 + 2 * M), 0)
ImageDraw.Draw(gl).text((M - x0, M - y0), '✦', font=spark, fill=255, anchor='la')
gl = gl.filter(ImageFilter.GaussianBlur(14))
bb = gl.point(lambda v: 255 if v > 0 else 0).getbbox()
gl = gl.crop(bb)
glow = (gl.width, gl.height, x0 - M + bb[0], y0 - M + bb[1], gl.tobytes())

# the X logo (a 26 px box): a wide outlined stroke top-left -> bottom-right and a thin one the other way, drawn 4x and
# downsampled; its image starts one pixel up and left of the box
XS = 26
big = Image.new('L', (XS * 4 + 8, XS * 4 + 8), 0)
dr = ImageDraw.Draw(big)
S = XS * 4
P = lambda pts: [(4 + u * S, 4 + v * S) for u, v in pts]
dr.polygon(P([(0.0, 0.0), (0.30, 0.0), (1.0, 1.0), (0.70, 1.0)]), fill=255)
dr.polygon(P([(0.115, 0.07), (0.27, 0.07), (0.885, 0.93), (0.73, 0.93)]), fill=0)
dr.polygon(P([(0.885, 0.0), (0.97, 0.0), (0.585, 0.44), (0.545, 0.385)]), fill=255)
dr.polygon(P([(0.455, 0.56), (0.415, 0.615), (0.115, 1.0), (0.03, 1.0)]), fill=255)
xl = big.resize((XS + 2, XS + 2), Image.LANCZOS)
xlogo = (xl.width, xl.height, -1, -1, xl.tobytes())

# colour tables for HDR output: sRGB code -> linear, and linear BT.2020 (1.0 = 203 cd/m2, the BT.2408 reference
# white) -> 10-bit PQ code, indexed by sqrt(linear) * 4095 (finer steps near black)
srgb_lin = [(c / 255) / 12.92 if c / 255 <= 0.04045 else ((c / 255 + 0.055) / 1.055) ** 2.4 for c in range(256)]
m1, m2, c1, c2, c3 = 0.1593017578125, 78.84375, 0.8359375, 18.8515625, 18.6875


def pq(y):
    yp = y ** m1
    return ((c1 + c2 * yp) / (1 + c3 * yp)) ** m2


pq_lut = [round(pq(((i / 4095) ** 2) * 203 / 10000) * 1023) for i in range(4096)]


def arr(vals, per=24):
    vals = list(vals)
    return ',\n'.join('  ' + ','.join(str(v) for v in vals[i:i + per]) for i in range(0, len(vals), per))


with open(OUT, 'w', newline='\n') as f:
    f.write('/* generated by gen_menu_font.py - do not edit. Rasterized from Priceup.otf (banner title),\n'
            ' * CologneSixty.ttf (menu rows/nav/footer/help), Font Awesome 7 Free Solid (icon column) and\n'
            ' * DejaVu Sans / Sans Bold (chevron, sparkle, stats). The supplied Priceup/Cologne fonts are not\n'
            ' * redistributed by this repository. Font Awesome Free icons: Fonticons, Inc., CC BY 4.0. */\n')
    f.write('#pragma once\n#include <stdint.h>\n\n')
    f.write('enum\n{\n' + ''.join(f'    {n},\n' for n, *_ in fonts) + '    MF_COUNT\n};\n')
    f.write('struct mf_glyph\n{\n    uint32_t cp;\n    int16_t w, h, xoff, yoff; /* ink box, from the pen (left, ascender) */\n'
            '    float adv;\n    uint32_t off; /* into g_mf_bits: w * h 4-bit values, low nibble first */\n};\n')
    f.write('struct mf_font\n{\n    uint16_t first, count, px;\n};\n')
    f.write('struct mf_image\n{\n    int16_t w, h, xoff, yoff;\n    const uint8_t *a; /* 8-bit coverage */\n};\n\n')
    f.write('static const mf_font g_mf_fonts[MF_COUNT] = {\n' +
            ''.join(f'    {{{a}, {c}, {p}}}, /* {n} */\n' for n, a, c, p in fonts) + '};\n')
    f.write(f'static const mf_glyph g_mf_glyphs[{len(glyphs)}] = {{\n')
    for cp, w, h, xo, yo, adv, off in glyphs:
        f.write(f'    {{0x{cp:x}, {w}, {h}, {xo}, {yo}, {adv:.4f}f, {off}}},\n')
    f.write('};\n')
    f.write(f'static const uint8_t g_mf_bits[{len(bits)}] = {{\n{arr(bits, 32)}\n}};\n')
    for nm, (w, h, xo, yo, data) in (('glow', glow), ('xlogo', xlogo)):
        f.write(f'static const uint8_t g_mf_{nm}_a[{len(data)}] = {{\n{arr(data, 32)}\n}};\n')
        f.write(f'static const mf_image g_mf_{nm} = {{{w}, {h}, {xo}, {yo}, g_mf_{nm}_a}};\n')
    f.write(f'#define MF_XLOGO_BOX {XS}\n')
    f.write('static const float g_mf_srgb_lin[256] = {\n' + arr((f'{v:.7f}f' for v in srgb_lin), 8) + '\n};\n')
    f.write('static const uint16_t g_mf_pq[4096] = {\n' + arr(pq_lut, 32) + '\n};\n')
print('wrote', OUT, len(glyphs), 'glyphs,', len(bits), 'bytes of 4-bit coverage, glow', glow[:4], 'x logo', xlogo[:4])
