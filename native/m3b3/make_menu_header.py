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


def palm(draw, x, base_y, height, lean, wr, color, lush=False):
    pts = []
    for k in range(30):
        t = k/29
        pts.append((x + lean*(t**1.7) + 6*math.sin(t*7)*t, base_y - height*t))
    for i in range(len(pts)-1):
        width = int(wr * (1 - 0.55*(i/(len(pts)-1))) * S)
        draw.line((pts[i], pts[i+1]), fill=color, width=max(2, width))
    tx, ty = pts[-1]
    # fronds: curved strokes
    angles = (-175, -155, -135, -115, -95, -75, -55, -35, -15, 5) if lush else (-170, -145, -120, -95, -70, -45, -20, 5)
    for ang in angles:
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
        leaf_n = 8 if lush else 6
        for j in range(1, leaf_n + 1):
            t = j/(leaf_n + 1)
            qx = (1-t)**2*tx + 2*(1-t)*t*mx + t*t*ex
            qy = (1-t)**2*ty + 2*(1-t)*t*my + t*t*ey
            for side in (-1, 1):
                dx = math.cos(a + math.pi/2)*length*(0.15 if lush else 0.12)*side
                dy = math.sin(a + math.pi/2)*length*(0.15 if lush else 0.12)*side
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
    horizon = int(h*0.64)

    # sunset sky: magenta-red at the top, coral, then warm orange at the horizon
    top = (176, 46, 88)
    mid = (232, 78, 70)
    bot = (255, 150, 62)
    for y in range(horizon):
        t = y / (horizon-1)
        if t < 0.60:
            u = t / 0.60
            c = tuple(int(top[i] + (mid[i]-top[i]) * u) for i in range(3))
        else:
            u = (t - 0.60) / 0.40
            c = tuple(int(mid[i] + (bot[i]-mid[i]) * u) for i in range(3))
        for x in range(w):
            px[x, y] = c

    d = ImageDraw.Draw(img, 'RGBA')

    # soft magenta clouds, heavier toward the corners
    random.seed(29)
    for i in range(9):
        cy = int(h * random.uniform(0.05, 0.30))
        cx = int(w * random.uniform(-0.02, 1.02))
        cw = int(w * random.uniform(0.08, 0.20))
        ch = max(2, int(h * random.uniform(0.012, 0.030)))
        a = int(random.uniform(26, 52))
        d.ellipse((cx-cw, cy-ch, cx+cw, cy+ch), fill=(140, 34, 76, a))

    # the sun, sitting low and partly behind the skyline
    cx, cy, r = int(w*0.50), int(h*0.555), int(h*0.168)
    for i in range(18, 0, -1):
        a = int(2 + 2*i)
        rr = int(r * (1 + i*0.065))
        d.ellipse((cx-rr, cy-rr, cx+rr, cy+rr), fill=(255, 186, 96, a))
    d.ellipse((cx-r, cy-r, cx+r, cy+r), fill=(255, 214, 120, 120))
    d.ellipse((cx-r*0.80, cy-r*0.80, cx+r*0.80, cy+r*0.80), fill=(255, 236, 160, 210))

    # skyline: dark navy towers across the horizon
    random.seed(23)
    buildings = []
    x = 0
    while x < w:
        bw = int(w * random.uniform(0.016, 0.042))
        bh = int(h * random.uniform(0.045, 0.125))
        if random.random() < 0.16:
            bh = int(h * random.uniform(0.125, 0.145))
        # keep a low gap under the sun so the disc stays readable
        if abs(x + bw*0.5 - cx) < w*0.055 and bh > h*0.075:
            bh = int(h*0.055)
        top_y = horizon - bh
        buildings.append((x, top_y, bw))
        d.rectangle((x, top_y, x+bw, horizon), fill=(11, 10, 34, 255))
        # a stepped roof on some towers
        if bw > w*0.028 and random.random() < 0.45:
            inset = max(2, int(bw*0.28))
            d.rectangle((x+inset, top_y-int(h*0.018), x+bw-inset, top_y), fill=(11, 10, 34, 255))
        x += bw + int(w * random.uniform(0.001, 0.004))

    # water: teal near the shore, deeper blue toward the bottom
    wtop = (0, 78, 116)
    wbot = (10, 28, 58)
    for y in range(horizon, h):
        t = (y - horizon) / (h - horizon - 1)
        c = tuple(int(wtop[i] + (wbot[i]-wtop[i]) * (t**0.85)) for i in range(3))
        for x in range(w):
            px[x, y] = c

    # thin dark shoreline
    d.rectangle((0, horizon-2, w, horizon), fill=(16, 8, 30, 255))
    d.line((0, horizon, w, horizon), fill=(255, 150, 90, 90), width=1)

    # reflections of the towers in the water
    for bx, bt, bw in buildings:
        rh = int((horizon - bt) * 0.34)
        d.rectangle((bx + bw*0.18, horizon, bx + bw*0.82, horizon + rh), fill=(4, 10, 28, 55))

    # the sun's reflection: a soft gold column with brighter ripple dashes
    half = int(w*0.078)
    for y in range(horizon, h):
        t = (y - horizon) / (h - horizon - 1)
        hw = int(half * (1 + 0.9*t))
        d.rectangle((cx-hw, y, cx+hw, y+1), fill=(255, 172, 74, 42))
    for i in range(1, 26):
        yy = horizon + int((h-horizon) * (i/26)**1.22)
        t = i / 26
        hw = int(w * (0.045 + 0.055*t) * random.uniform(0.55, 1.05))
        ox = int(random.uniform(-w*0.012, w*0.012))
        a = int(165 * (1 - 0.55*t))
        d.rectangle((cx+ox-hw, yy, cx+ox+hw, yy+max(1, S//2)), fill=(255, 214, 138, a))

    # warm bands just below the shoreline
    for i in range(1, 7):
        yy = horizon + int((h-horizon) * (i/26)**1.3)
        d.line((0, yy, w, yy), fill=(255, 128, 92, 62 - i*6), width=1)

    # horizontal ripples across the water
    for i in range(1, 26):
        yy = horizon + int((h-horizon) * (i/26)**1.30)
        t = i / 26
        a = int(64 * (1 - 0.7*t)) + 8
        d.line((0, yy, w, yy), fill=(255, 160, 120, a), width=1)
        if i < 14:
            step = int(w*0.13) + i*4
            ox = (i*41) % max(1, step)
            for x0 in range(ox, w, step):
                d.line((x0, yy, min(w, x0 + step*0.40), yy), fill=(255, 205, 150, 26), width=1)

    # palm silhouettes framing the edges
    dark = (18, 8, 32, 255)
    random.seed(31)
    palm(d, int(w*0.035), int(h*1.02), int(h*0.78), 24, 13, dark, lush=True)
    palm(d, int(w*0.130), int(h*1.03), int(h*0.62), -12, 9, (15, 7, 28, 240), lush=True)
    palm(d, int(w*0.930), int(h*1.02), int(h*0.80), -26, 14, dark, lush=True)
    palm(d, int(w*0.860), int(h*1.03), int(h*0.68), 11, 10, (15, 7, 28, 240), lush=True)
    palm(d, int(w*0.985), int(h*0.99), int(h*0.54), -7, 8, (14, 6, 26, 220), lush=True)

    return img.filter(ImageFilter.GaussianBlur(0.8)).resize((W, H), Image.LANCZOS)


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
