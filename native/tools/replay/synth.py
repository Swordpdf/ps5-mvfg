"""A synthetic replay set with a known answer, to check the replay hosts without a console capture, and to see what a
rule does where the right picture is known exactly.

  python -I native/tools/replay/synth.py make <name> [--zoom 1.12] [--no-car]
  python -I native/tools/replay/synth.py score <name> <gen-tag> [<gen-tag> ...]

`make` writes native/m3b3/runs/replay-<name>/ like a prepared capture (in/, A.png, B.png) plus truth.png and
truth.words: the generated frame at t = 0.5 as it should be. The scene is driving straight, seen from behind:
  - a road below the horizon that grows about the vanishing point by `zoom` a frame (1.12: 146 px a frame at the bottom
    edge of the 4K frame), with lane marks and grain, depth as a ground plane's - so the band along the bottom and the
    side edges is where the road leaves the screen (nothing of B lands there);
  - a static sky above;
  - unless --no-car: a block that stays put on the screen (the player's car: no motion, an upright surface standing
    on the road at its lower edge) and a shadow that stays put on the screen too, on the road before it - the road moves under both.
Motion follows the game's convention (mvfg.comp): render pixels, from the current frame to the previous one,
F_k(p) = F_{k-1}(p + s m_k(p / s)); depth is reversed-Z, metres = 0.05 / d. The world's alpha is 0 (no UI mark).

`score` compares gen-<tag>.raw with the truth: the mean absolute difference (8-bit levels) and the share of pixels
more than 24 levels off, over the whole road and in each region (interior, exit band, shadow, around the car).
"""
import argparse
import os
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
RUNS = os.path.join(REPO, "native", "m3b3", "runs")
W4, H4, RW, RH = 3840, 2160, 2560, 1440
S = W4 / RW
CX, HY = 1920.0, 800.0  # the vanishing point (4K px)
FOCAL = 2000.0          # metres = FOCAL / (y - HY): 1.47 m at the bottom edge, 40 m 50 px under the horizon
CAR = (1500, 1250, 2340, 1750)     # x0, y0, x1, y1 (4K px), still on the screen
SHADOW = (1400, 1650, 2440, 1950)  # still on the screen, on the road before the car
SEQ_A = 1000


def run_dir(name):
    return os.path.join(RUNS, "replay-" + name)


def _noise(shape, cell, seed):
    """value noise: a random grid `cell` px apart, bilinear between its points; 0..1"""
    rng = np.random.default_rng(seed)
    gh, gw = shape[0] // cell + 3, shape[1] // cell + 3
    g = rng.random((gh, gw), dtype=np.float32)
    return g, cell


def _sample(noise, x, y):
    g, cell = noise
    fx, fy = x / cell + 1.0, y / cell + 1.0
    ix = np.clip(np.floor(fx).astype(np.int32), 0, g.shape[1] - 2)
    iy = np.clip(np.floor(fy).astype(np.int32), 0, g.shape[0] - 2)
    wx, wy = np.clip(fx - ix, 0, 1), np.clip(fy - iy, 0, 1)
    return ((g[iy, ix] * (1 - wx) + g[iy, ix + 1] * wx) * (1 - wy) +
            (g[iy + 1, ix] * (1 - wx) + g[iy + 1, ix + 1] * wx) * wy)


class Scene:
    def __init__(self, zoom, car):
        self.zoom, self.car = zoom, car
        self.fine = _noise((H4, W4), 3, 1)
        self.mid = _noise((H4, W4), 24, 2)
        self.sky = _noise((H4, W4), 160, 3)

    def road(self, x, y):
        """frame A's road at A's screen position (x, y): RGB float 0..255. Defined for y > HY."""
        d = np.maximum(y - HY, 1.0)
        # ground-plane coordinates: X across (metres), Z along (metres from the camera)
        z = FOCAL / d
        xm = (x - CX) / d * 1.5
        grey = 70.0 + 50.0 * _sample(self.fine, x, y) + 30.0 * _sample(self.mid, x, y)
        rgb = np.stack([grey, grey, grey * 1.04], -1)
        # lane marks: dashes 3 m long every 9 m, 0.15 m wide, 1.8 m either side; solid edge lines at 5.4 m
        dash = (np.mod(z, 9.0) < 3.0) & (np.abs(np.abs(xm) - 1.8) < 0.075)
        edge = np.abs(np.abs(xm) - 5.4) < 0.1
        rgb[dash | edge] = (225.0, 225.0, 215.0)
        yellow = np.abs(xm) < 0.06
        rgb[yellow] = (215.0, 180.0, 40.0)
        return rgb

    def frame(self, k):
        """k = 0: frame A, 1: frame B, 0.5: the truth at t = 0.5 (the shader's own model: positions linear in t)"""
        ys, xs = np.mgrid[0:H4, 0:W4].astype(np.float32)
        xs += 0.5
        ys += 0.5
        f = 1.0 + k * (self.zoom - 1.0)
        img = self.road(CX + (xs - CX) / f, HY + (ys - HY) / f)
        sky = ys <= HY
        s = 150.0 + 60.0 * _sample(self.sky, xs, ys)
        img[sky] = np.stack([s * 0.75, s * 0.85, s], -1)[sky]
        if self.car:
            x0, y0, x1, y1 = SHADOW
            sh = (xs >= x0) & (xs < x1) & (ys >= y0) & (ys < y1)
            img[sh] *= 0.35
            x0, y0, x1, y1 = CAR
            car = (xs >= x0) & (xs < x1) & (ys >= y0) & (ys < y1)
            body = 40.0 + 25.0 * (np.mod(xs - x0, 120.0) < 8.0) + 60.0 * (ys > y1 - 90) * (np.mod(xs - x0, 420.0) < 120.0)
            img[car] = np.stack([body * 1.6, body * 0.5, body * 0.4], -1)[car]
        return np.clip(img + 0.5, 0, 255).astype(np.uint8)

    def motion_depth(self):
        """a frame's motion (render px, to the previous frame) and depth at the render size - the same for A and B: the
        road is a plane fixed to the camera and the speed is steady"""
        ys, xs = np.mgrid[0:RH, 0:RW].astype(np.float32)
        x, y = (xs + 0.5) * S, (ys + 0.5) * S
        k = 1.0 / self.zoom - 1.0
        mx, my = (x - CX) * k / S, (y - HY) * k / S
        d = 0.05 / (FOCAL / np.maximum(y - HY, 1.0))
        sky = y <= HY
        mx[sky] = my[sky] = 0.0
        d[sky] = 0.05 / 5000.0
        if self.car:
            x0, y0, x1, y1 = CAR
            car = (x >= x0) & (x < x1) & (y >= y0) & (y < y1)
            mx[car] = my[car] = 0.0
            # an upright surface standing on the road at its lower edge, a little nearer than the road there: the
            # road before it on the screen is nearer still, the road behind it farther (4.5 m made the car lose its
            # lower edge to the road's texels that land on it)
            d[car] = 0.05 / (0.93 * FOCAL / (y1 - HY))
        return mx.astype(np.float32), my.astype(np.float32), d.astype(np.float32)


def words(rgb):
    w = rgb.astype(np.uint32)
    return np.ascontiguousarray(w[..., 0] | (w[..., 1] << 8) | (w[..., 2] << 16))  # alpha 0: the world


def cmd_make(a):
    d = run_dir(a.name)
    os.makedirs(os.path.join(d, "in"), exist_ok=True)
    sc = Scene(a.zoom, not a.no_car)
    for tag, k in (("A", 0.0), ("B", 1.0)):
        img = sc.frame(k)
        words(img).tofile(os.path.join(d, "in", f"{tag}.words"))
        Image.fromarray(img).save(os.path.join(d, f"{tag}.png"))
        mx, my, dep = sc.motion_depth()
        (mx.astype(np.float16).view(np.uint16).astype(np.uint32) |
         (my.astype(np.float16).view(np.uint16).astype(np.uint32) << 16)).tofile(os.path.join(d, "in", f"{tag}.mv"))
        dep.tofile(os.path.join(d, "in", f"{tag}.depth"))
    truth = sc.frame(0.5)
    words(truth).tofile(os.path.join(d, "truth.words"))
    Image.fromarray(truth).save(os.path.join(d, "truth.png"))
    open(os.path.join(d, "in", "params.txt"), "w").write(f"{RW} {RH} {RW} {RH} {SEQ_A} 0\n")
    open(os.path.join(d, "synth.txt"), "w").write(f"zoom {a.zoom} car {int(not a.no_car)}\n")
    print(f"made {d}: zoom {a.zoom} ({(H4 - HY) * (1 - 1 / a.zoom):.0f} px a frame at the bottom edge), "
          f"car {'no' if a.no_car else 'yes'}")


def regions(zoom, car):
    """name -> mask (4K), over the road only"""
    ys, xs = np.mgrid[0:H4, 0:W4].astype(np.float32)
    xs += 0.5
    ys += 0.5
    road = ys > HY + 40
    # where the generated frame's pixel comes from a place B does not have (it left the screen): the exit band
    f = zoom / (1.0 + 0.5 * (zoom - 1.0))
    bx, by = CX + (xs - CX) * f, HY + (ys - HY) * f
    band = road & ((by >= H4) | (bx < 0) | (bx >= W4))
    out = {"road": road, "exit band": band}
    if car:
        x0, y0, x1, y1 = CAR
        carm = (xs >= x0) & (xs < x1) & (ys >= y0) & (ys < y1)
        near = (xs >= x0 - 200) & (xs < x1 + 200) & (ys >= y0 - 100) & (ys < H4) & ~carm
        sx0, sy0, sx1, sy1 = SHADOW
        sh = (xs >= sx0 - 60) & (xs < sx1 + 60) & (ys >= sy0 - 60) & (ys < sy1 + 60) & ~carm
        out["shadow (+60 px)"] = road & sh
        out["around the car"] = road & near & ~sh
        out["road, elsewhere"] = road & ~band & ~near & ~sh & ~carm
        out["road"] = road & ~carm
    else:
        out["road, elsewhere"] = road & ~band
    return out


def cmd_score(a):
    d = run_dir(a.name)
    t = open(os.path.join(d, "synth.txt")).read().split()
    zoom, car = float(t[1]), int(t[3]) != 0
    truth = np.fromfile(os.path.join(d, "truth.words"), np.uint32).reshape(H4, W4)
    tr = np.stack([(truth >> s) & 255 for s in (0, 8, 16)], -1).astype(np.int16)
    reg = regions(zoom, car)
    names = list(reg)
    print(f"{'':<14}" + "".join(f"{n:>22}" for n in names))
    print(f"{'pixels':<14}" + "".join(f"{int(reg[n].sum()):>22}" for n in names))
    for tag in a.tags:
        g = np.fromfile(os.path.join(d, f"gen-{tag}.raw"), np.uint32).reshape(H4, W4)
        gr = np.stack([(g >> s) & 255 for s in (0, 8, 16)], -1).astype(np.int16)
        err = np.abs(gr - tr).max(-1)
        print(f"{tag:<14}" + "".join(f"{err[reg[n]].mean():>12.2f} {100.0 * (err[reg[n]] > 24).mean():>7.2f} %" for n in names))
        e8 = np.clip(err * 4, 0, 255).astype(np.uint8)
        Image.fromarray(e8).resize((W4 // 2, H4 // 2), Image.BILINEAR).save(os.path.join(d, f"err-{tag}.png"))
    print("(mean absolute difference in 8-bit levels, share of pixels over 24 levels off; err-<tag>.png = 4 x the "
          "difference, half size)")


ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
sp = ap.add_subparsers(dest="cmd", required=True)
p = sp.add_parser("make")
p.add_argument("name")
p.add_argument("--zoom", type=float, default=1.12, help="the road's growth about the vanishing point per frame")
p.add_argument("--no-car", action="store_true", help="the road and the sky only")
p.set_defaults(fn=cmd_make)
p = sp.add_parser("score")
p.add_argument("name")
p.add_argument("tags", nargs="+")
p.set_defaults(fn=cmd_score)
a = ap.parse_args()
a.fn(a)
