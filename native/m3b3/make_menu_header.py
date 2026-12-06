"""Generate native/m3b3/menu_header.h: original 820 x 205 banners for the Aera-style menu.

PALM is the blue palm scene the menu has always used. VICE is a brighter coastal scene with
hills, a sun glow and palms on the right. No third-party image is used. Run with Pillow installed:
    python3 native/m3b3/make_menu_header.py
"""
import os
from PIL import Image, ImageDraw, ImageFilter
import math, random

W, H = 820, 205
S = 2
w, h = W*S, H*S


def palm(draw, x, base_y, height, lean, wr, color):
    pts = []
    for k in range(30):
        t = k/29
        pts.append((x + lean*(t**1.7) + 6*math.sin(t*7)*t, base_y - height*t))
    for i in range(len(pts)-1):
        width = int(wr * (1 - 0.55*(i/(len(pts)-1))) * S)
        draw.line((pts[i], pts[i+1]), fill=color, width=max(2, width))
    tx, ty = pts[-1]
    # fronds: curved strokes
    for ang in (-170, -145, -120, -95, -70, -45, -20, 5):
        a = math.radians(ang + random.uniform(-5, 5))
        length = height * random.uniform(0.28, 0.42)
        ex = tx + math.cos(a)*length
        ey = ty + math.sin(a)*length*0.55 + length*0.18
        mx = tx + math.cos(a)*length*0.55
        my = ty + math.sin(a)*length*0.20 - length*0.10
        for j in range(10):
            t0, t1 = j/10, (j+1)/10
            def q(t):
                return ((1-t)**2*tx + 2*(1-t)*t*mx + t*t*ex,
                        (1-t)**2*ty + 2*(1-t)*t*my + t*t*ey)
            p0, p1 = q(t0), q(t1)
            draw.line((p0, p1), fill=color, width=max(2, int(wr*0.55*S*(1-0.6*t0))))
        # leaflets
        for j in range(1, 7):
            t = j/7
            qx = (1-t)**2*tx + 2*(1-t)*t*mx + t*t*ex
            qy = (1-t)**2*ty + 2*(1-t)*t*my + t*t*ey
            for side in (-1, 1):
                dx = math.cos(a + math.pi/2)*length*0.12*side
                dy = math.sin(a + math.pi/2)*length*0.12*side
                draw.line((qx, qy, qx+dx, qy+dy+length*0.05), fill=color, width=max(1, int(wr*0.35*S)))


def make_palm():
    img = Image.new('RGB', (w, h))
    px = img.load()
    # vertical gradient: deep navy -> ocean blue
    top = (3, 18, 38)
    bot = (0, 92, 150)
    for y in range(h):
        t = y / (h-1)
        # ease the bottom toward a lighter cyan
        c = tuple(int(top[i] + (bot[i]-top[i]) * (t**0.85)) for i in range(3))
        for x in range(w):
            px[x, y] = c

    d = ImageDraw.Draw(img, 'RGBA')

    # sun / glow behind the right palms
    cx, cy, r = int(w*0.80), int(h*0.60), int(h*0.34)
    for i in range(18, 0, -1):
        a = int(8 + 2*i)
        rr = int(r * (1 + i*0.10))
        d.ellipse((cx-rr, cy-rr, cx+rr, cy+rr), fill=(0, 186, 255, a))
    d.ellipse((cx-r, cy-r, cx+r, cy+r), fill=(120, 230, 255, 70))
    d.ellipse((cx-r*0.72, cy-r*0.72, cx+r*0.72, cy+r*0.72), fill=(190, 245, 255, 90))

    # the shore line: the hills and the water meet here, and every hill runs down to it
    horizon = int(h*0.74)

    # distant hills, based on the shore line (no gap between the hills and the water)
    d.polygon([(0, horizon), (int(w*0.16), int(h*0.55)), (int(w*0.32), int(h*0.70)),
               (int(w*0.46), int(h*0.60)), (int(w*0.58), int(h*0.73)), (int(w*0.58), horizon)],
              fill=(2, 26, 48, 255))
    d.polygon([(int(w*0.52), horizon), (int(w*0.68), int(h*0.57)), (int(w*0.82), int(h*0.70)),
               (int(w*0.94), int(h*0.62)), (w, int(h*0.70)), (w, horizon)],
              fill=(2, 28, 52, 255))

    # water line and a subtle grid
    d.rectangle((0, horizon, w, h), fill=(0, 32, 58, 255))
    d.line((0, horizon, w, horizon), fill=(0, 150, 210, 80), width=max(1, S))
    for i in range(1, 8):
        y = horizon + int((h-horizon) * (i/8)**1.5)
        d.line((0, y, w, y), fill=(0, 150, 210, 40), width=1)
    for i in range(-10, 24):
        x = int(w*0.5 + i*(w*0.09))
        d.line((x, horizon, int(w*0.5 + (x-w*0.5)*2.7), h), fill=(0, 150, 210, 28), width=1)

    # palm silhouettes
    random.seed(7)
    palm(d, int(w*0.04), int(h*0.98), int(h*0.74), 22, 13, (1, 12, 24, 255))
    palm(d, int(w*0.135), int(h*1.00), int(h*0.58), -10, 9, (1, 14, 28, 235))
    palm(d, int(w*0.93), int(h*0.99), int(h*0.80), -24, 14, (1, 12, 24, 255))
    palm(d, int(w*0.855), int(h*1.01), int(h*0.62), 12, 10, (1, 14, 28, 235))
    palm(d, int(w*0.985), int(h*0.95), int(h*0.52), -6, 8, (1, 12, 24, 220))

    # a soft blur to blend the silhouettes and the sun rings
    return img.filter(ImageFilter.GaussianBlur(1.1)).resize((W, H), Image.LANCZOS)


def make_vice():
    img = Image.new('RGB', (w, h))
    px = img.load()
    # bright tropical sky: navy at the top, azure at the water line
    top = (8, 26, 74)
    bot = (0, 146, 214)
    for y in range(h):
        t = y / (h-1)
        c = tuple(int(top[i] + (bot[i]-top[i]) * (t**0.78)) for i in range(3))
        for x in range(w):
            px[x, y] = c

    d = ImageDraw.Draw(img, 'RGBA')

    # a big low sun behind the right palms, with soft rings
    cx, cy, r = int(w*0.79), int(h*0.47), int(h*0.24)
    for i in range(22, 0, -1):
        a = int(4 + 2*i)
        rr = int(r * (1 + i*0.075))
        d.ellipse((cx-rr, cy-rr, cx+rr, cy+rr), fill=(60, 205, 255, a))
    d.ellipse((cx-r, cy-r, cx+r, cy+r), fill=(120, 232, 255, 65))
    d.ellipse((cx-r*0.70, cy-r*0.70, cx+r*0.70, cy+r*0.70), fill=(215, 250, 255, 110))

    horizon = int(h*0.66)

    # far hills, then a dark foreground ridge along the left and centre
    d.polygon([(0, horizon), (int(w*0.10), int(h*0.45)), (int(w*0.22), int(h*0.58)),
               (int(w*0.34), int(h*0.44)), (int(w*0.47), int(h*0.60)), (int(w*0.60), horizon)],
              fill=(22, 92, 140, 255))
    d.polygon([(int(w*0.30), horizon), (int(w*0.44), int(h*0.50)), (int(w*0.56), int(h*0.62)),
               (int(w*0.68), int(h*0.52)), (int(w*0.80), horizon)],
              fill=(10, 56, 100, 255))
    d.polygon([(0, horizon), (int(w*0.06), int(h*0.58)), (int(w*0.16), int(h*0.66)),
               (int(w*0.30), int(h*0.58)), (int(w*0.42), int(h*0.68)), (int(w*0.55), horizon)],
              fill=(2, 20, 44, 255))

    # water: a slightly lighter band, bright wave lines, and a soft perspective grid
    d.rectangle((0, horizon, w, h), fill=(0, 44, 86, 235))
    d.line((0, horizon, w, horizon), fill=(120, 240, 255, 110), width=max(1, S))
    for i in range(1, 14):
        yy = horizon + int((h-horizon) * (i/14)**1.7)
        a = 70 if i < 4 else 34 if i < 9 else 20
        d.line((0, yy, w, yy), fill=(90, 226, 255, a), width=max(1, S if i < 4 else 1))
        # short dashes give the water some movement
        if i >= 4:
            step = int(w*0.11) + i*5
            ox = int(w*0.03) + (i*37) % max(1, step)
            for x0 in range(ox, w, step):
                d.line((x0, yy, min(w, x0 + step*0.45), yy), fill=(150, 240, 255, 26), width=1)
    for i in range(-8, 20):
        x = int(w*0.42 + i*(w*0.085))
        d.line((x, horizon, int(w*0.42 + (x-w*0.42)*2.4), h), fill=(90, 220, 255, 22), width=1)

    # palms on the right, and one smaller pair on the far left for depth
    random.seed(11)
    palm(d, int(w*0.905), int(h*1.02), int(h*0.86), -26, 15, (1, 14, 30, 255))
    palm(d, int(w*0.845), int(h*1.03), int(h*0.68), 10, 11, (2, 18, 36, 240))
    palm(d, int(w*0.975), int(h*0.99), int(h*0.56), -8, 8, (1, 16, 32, 225))
    palm(d, int(w*0.055), int(h*1.01), int(h*0.46), 14, 7, (2, 20, 40, 210))

    return img.filter(ImageFilter.GaussianBlur(1.0)).resize((W, H), Image.LANCZOS)


headers = [('palm', make_palm()), ('vice', make_vice())]

out = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'menu_header.h')
with open(out, 'w', newline='\n') as f:
    f.write('/* menu_header.h - generated by make_menu_header.py; do not edit.\n'
            ' * Original 820 x 205 banners for the Aera-style menu: PALM (the blue palm scene)\n'
            ' * and VICE (a brighter coastal scene). */\n')
    f.write('#pragma once\n#include <stdint.h>\n\n')
    f.write('#define AC_HDR_W %d\n#define AC_HDR_H %d\n' % (W, H))
    for name, img in headers:
        px = list(img.getdata())
        f.write('static const uint32_t g_ac_header_%s[%d] = {\n' % (name, W * H))
        for i in range(0, len(px), 10):
            f.write('  ' + ','.join('0x%02x%02x%02x' % (r, g, b) for r, g, b in px[i:i+10]) + ',\n')
        f.write('};\n')
    f.write('static const uint32_t *const g_ac_headers[2] = {g_ac_header_palm, g_ac_header_vice};\n')
print('wrote', out, W, H)
