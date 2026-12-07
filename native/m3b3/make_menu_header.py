"""Generate native/m3b3/menu_header.h: original 820 x 205 banners for the Riviera-style menu.

PALM is the blue palm scene the menu has always used. VICE is a brighter coastal scene with
hills, a sun glow and palms on the right. No third-party image is used. Run with Pillow installed:
    python3 native/m3b3/make_menu_header.py
"""
import os
from PIL import Image, ImageDraw, ImageFilter
import math, random
import numpy as np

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


def palm_lush(draw, x, base_y, height, lean, wr, color):
    """A palm silhouette: curved tapered trunk and a crown of long feathery fronds."""
    steps = 34
    pts = []
    for k in range(steps):
        t = k/(steps-1)
        pts.append((x + lean*(t**1.65) + 4.5*math.sin(t*4.2)*t, base_y - height*t))
    for i in range(steps-1):
        t = i/(steps-1)
        wdt = wr*S*(1.0 - 0.55*t)
        draw.line((pts[i], pts[i+1]), fill=color, width=max(2, int(wdt)))
    tx, ty = pts[-1]

    n = 11
    for fi in range(n):
        ang = math.radians(-200 + 220*fi/(n-1) + random.uniform(-5, 5))
        length = height*random.uniform(0.48, 0.60)
        droop = 0.08 + 0.20*abs(math.cos(ang))
        ex = tx + math.cos(ang)*length
        ey = ty + math.sin(ang)*length*0.80 + length*droop
        mx = tx + math.cos(ang)*length*0.55
        my = ty + math.sin(ang)*length*0.28 - length*0.10

        def q(t):
            return ((1-t)**2*tx + 2*(1-t)*t*mx + t*t*ex,
                    (1-t)**2*ty + 2*(1-t)*t*my + t*t*ey)

        # the frond's spine
        segs = 14
        for j in range(segs):
            t0, t1 = j/segs, (j+1)/segs
            p0, p1 = q(t0), q(t1)
            draw.line((p0, p1), fill=color, width=max(1, int(wr*0.45*S*(1 - 0.72*t0))))

        # leaflets: shorter near the base and the tip, longest in the middle
        nleaf = 15
        for j in range(1, nleaf + 1):
            t = j/(nleaf + 1)
            qx, qy = q(t)
            dx = 2*(1-t)*(mx-tx) + 2*t*(ex-mx)
            dy = 2*(1-t)*(my-ty) + 2*t*(ey-my)
            norm = math.hypot(dx, dy)
            if norm < 0.001:
                continue
            ux, uy = dx/norm, dy/norm
            ll = length*(0.050 + 0.080*math.sin(math.pi*min(1.0, t*1.10)))
            for side in (-1, 1):
                lx = qx + (-uy*side)*ll + ux*ll*0.38
                ly = qy + (ux*side)*ll + uy*ll*0.38 + ll*0.14
                draw.line((qx, qy, lx, ly), fill=color, width=max(1, int(wr*0.22*S)))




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
    # deep indigo with soft purple glows, worked out per pixel so there are no rings
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    tt = yy / float(h-1)
    top = np.array([7, 5, 24], np.float32)
    bot = np.array([16, 9, 40], np.float32)
    base = top[None, None, :] + (bot-top)[None, None, :] * (tt[..., None]**0.90)

    def glow(cx, cy, rx, ry, col, amp):
        d = ((xx - cx*w)/(rx*w))**2 + ((yy - cy*h)/(ry*h))**2
        g = amp * np.exp(-d*2.0)
        return g[..., None] * np.array(col, np.float32)[None, None, :]

    lit = base
    lit = lit + glow(0.50, 0.62, 0.46, 0.44, (118, 44, 188), 0.30)
    lit = lit + glow(0.09, 0.42, 0.17, 0.22, (88, 30, 155), 0.24)
    lit = lit + glow(0.91, 0.40, 0.18, 0.23, (88, 30, 155), 0.24)
    lit = lit + glow(0.50, 0.94, 0.60, 0.18, (40, 16, 74), 0.35)
    img = Image.fromarray(np.clip(lit, 0, 255).astype(np.uint8), 'RGB')
    d = ImageDraw.Draw(img, 'RGBA')

    # palms framing the edges; the pair is larger, with a smaller one behind
    random.seed(41)
    dark = (3, 2, 11, 255)
    soft = (6, 3, 16, 240)
    palm_lush(d, int(w*0.045), int(h*1.03), int(h*0.62), 24, 14, dark)
    palm_lush(d, int(w*0.150), int(h*1.04), int(h*0.48), -10, 9, soft)
    palm_lush(d, int(w*0.955), int(h*1.03), int(h*0.64), -24, 15, dark)
    palm_lush(d, int(w*0.850), int(h*1.04), int(h*0.50), 11, 10, soft)
    palm_lush(d, int(w*0.995), int(h*0.99), int(h*0.40), -7, 8, (5, 2, 14, 225))

    return img.filter(ImageFilter.GaussianBlur(0.9)).resize((W, H), Image.LANCZOS)


headers = [('palm', make_palm()), ('vice', make_vice())]

out = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'menu_header.h')
with open(out, 'w', newline='\n') as f:
    f.write('/* menu_header.h - generated by make_menu_header.py; do not edit.\n'
            ' * Original 820 x 205 banners for the Riviera-style menu: PALM (the blue palm scene)\n'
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
