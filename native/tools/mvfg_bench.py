"""Synthetic benchmark for MVFG's motion-vector frame generator (PC only; no console, no game capture).

mvfg_proto.py needs a calibration run from the console. This builds a deterministic 2.5D scene with known colour,
motion and depth, so a change to the interpolation can be measured on any PC: the same inputs as the console path
(final frames at display resolution, motion + depth at render resolution), ground truth at t = 1/3 and 2/3, and the
aura / disocclusion numbers from MVFG-DESIGN.md.

The scene: a fast background (the design's 130 render px/frame at 2560 wide), a midground pillar (62), a slow
character (15) and a static opaque HUD. The depth steps at the character and the pillar are where LSFG leaves its
aura; the HUD exercises the static-overlay rule. Motion vectors are exact per layer, current -> previous, render
pixels; depth is reversed-Z (metres = 0.05 / d), like the game's buffers.

This is the CPU reference, not a build of mvfg.comp: it catches design regressions (visibility, hole fill, HUD)
before a console build; a shader change still needs the console A/B.

Methods compared:
  blend  (A + B) / 2
  naive  A and B both warped by B's vector field, averaged - no depth, no visibility test
  mvfg   MVFG-DESIGN.md option B: 3x3 nearest-depth dilation, scatter B's texels to time t with a depth test, fill
         the holes with the farthest neighbouring motion, two-sided A visibility, static-HUD rule.

Metrics (luma 0..255, a border excluded): MAE, scene MAE (HUD excluded), PSNR, edge MAE within 24 px of a depth
step, newly-revealed MAE and the percentage of those pixels wrong by more than 24. Lower is better.

usage: python -I mvfg_bench.py [--out DIR] [--quick] [--width 1920] [--height 1080] [--render-width 1280]
       [--seed 7] [--t 0.3333333333 0.6666666667]
"""
import argparse
import json
import os
import time

import numpy as np
from PIL import Image, ImageDraw

NEAR = 0.05
W0 = 2560.0  # the design's render width, where the measured velocities apply
# layer velocities in render pixels per frame at W0: x, y (previous -> current)
VEL = {0: (130.0, 0.0), 1: (62.0, -4.0), 2: (15.0, -3.0)}
Z = {0: 40.0, 1: 9.0, 2: 1.8}  # metres
BG, MID, FG, HUD = 0, 1, 2, 3

ap = argparse.ArgumentParser()
ap.add_argument("--out", help="output directory (default: native/m3b3/runs/bench-<stamp>)")
ap.add_argument("--quick", action="store_true", help="960x540 output, 640x360 vectors (about a quarter of the work)")
ap.add_argument("--width", type=int, default=1920)
ap.add_argument("--height", type=int, default=1080)
ap.add_argument("--render-width", type=int, default=1280,
                help="motion/depth width (default 1280 for a 1920 output, the design's 1.5x)")
ap.add_argument("--seed", type=int, default=7, help="texture phase seed (the same seed gives the same scene)")
ap.add_argument("--t", type=float, nargs="+", default=[1 / 3, 2 / 3])
ap.add_argument("--no-save", action="store_true", help="metrics only, no PNGs")
ap.add_argument("--json", action="store_true", help="also print the metrics JSON")
a = ap.parse_args()

if a.quick:
    a.width, a.height, a.render_width = 960, 540, 640
if a.width % 2 or a.height % 2:
    raise SystemExit("width and height must be even")
SX = a.width / a.render_width
SY = SX  # the design is 1.5x in both axes; render_height follows from it
RH = max(1, round(a.height / SY))
if abs(a.width / a.render_width - a.height / RH) > 0.02:
    raise SystemExit("width/render-width and height/render-height must match (use the same aspect)")
W, H, RW = a.width, a.height, a.render_width
VSCALE = RW / W0  # the measured velocities are at 2560 render px
PH = np.random.default_rng(a.seed).uniform(0, 2 * np.pi, 6)  # texture phases; the same seed gives the same scene
stamp = time.strftime("%Y%m%d-%H%M%S")
out = a.out or os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "m3b3", "runs", "bench-" + stamp)
os.makedirs(out, exist_ok=True)

xs = np.arange(W, dtype=np.float32)[None, :]
ys = np.arange(H, dtype=np.float32)[:, None]
xr = np.arange(RW, dtype=np.float32)[None, :]
yr = np.arange(RH, dtype=np.float32)[:, None]
x4, y4 = np.meshgrid(np.arange(W, dtype=np.float32), np.arange(H, dtype=np.float32))


# ---------------- the scene ----------------
def bg_texture(x, y):
    """a teal wall with grids and window blocks; x, y in display pixels"""
    u, v = x / W, y / W
    r = 74 + 42 * np.sin(2 * np.pi * (3.0 * u + 0.6 * v) + PH[0]) + \
        20 * np.cos(2 * np.pi * (5.3 * v - 1.1 * u) + PH[1]) + 12 * np.sin(2 * np.pi * (9.1 * u + 7.3 * v) + PH[2])
    g = 108 + 38 * np.sin(2 * np.pi * (2.4 * v + 1.2 * u) + 1.0 + PH[2]) + \
        18 * np.cos(2 * np.pi * (7.1 * u - v) + PH[3]) + 10 * np.sin(2 * np.pi * (11.3 * u + 5.9 * v) + PH[0])
    b = 128 + 34 * np.sin(2 * np.pi * (v * 3.7 - u * 2.2) + 2.0 + PH[1]) + \
        16 * np.cos(2 * np.pi * (9.7 * v + u) + PH[4]) + 10 * np.sin(2 * np.pi * (13.1 * u - 4.3 * v) + PH[5])
    grid = ((u * 12) % 1 < 0.018) | ((v * 12) % 1 < 0.018)
    r = np.where(grid, r * 0.42, r)
    g = np.where(grid, g * 0.42, g)
    b = np.where(grid, b * 0.42, b)
    win = ((np.floor(u * 12).astype(np.int32) % 4) == 0) & ((np.floor(v * 12).astype(np.int32) % 3) == 0)
    r = np.where(win, r + 28, r)
    g = np.where(win, g + 22, g)
    b = np.where(win, b + 12, b)
    return np.stack([r, g, b], axis=2).astype(np.float32)


def mid_texture(x, y, cx, cy, hw, hh):
    """a warm pillar; local coordinates so the pattern moves with it"""
    u = (x - cx) / (2 * hw)
    v = (y - cy) / (2 * hh)
    r = 152 + 30 * np.sin(2 * np.pi * (4 * u + 1.5 * v) + PH[0]) + \
        14 * np.cos(2 * np.pi * (9 * v - 2 * u) + PH[1])
    g = 84 + 24 * np.sin(2 * np.pi * (3 * v - 1.2 * u) + 0.7 + PH[2]) + \
        10 * np.cos(2 * np.pi * (7 * u + v) + PH[3])
    b = 56 + 18 * np.sin(2 * np.pi * (5 * u + 4 * v) + 1.6 + PH[4]) + \
        8 * np.cos(2 * np.pi * (11 * u - 3 * v) + PH[5])
    stripe = ((u * 9 + v * 2) % 1) < 0.12
    r = np.where(stripe, r * 0.62, r)
    g = np.where(stripe, g * 0.62, g)
    b = np.where(stripe, b * 0.62, b)
    return np.stack([r, g, b], axis=2).astype(np.float32)


def char_texture(x, y, cx, cy, hw, hh):
    """a suited figure with a bright chest stripe and a face; local coordinates move with it"""
    u = (x - cx) / hw
    v = (y - cy) / hh
    r = 48 + 12 * np.cos(3.0 * u + PH[0]) + 8 * np.sin(7.0 * v + PH[1])
    g = 72 + 16 * np.cos(2.2 * u + 0.5 + PH[2]) + 7 * np.sin(6.0 * v + PH[3])
    b = 122 + 18 * np.cos(1.8 * u + 1.2 + PH[4]) + 9 * np.sin(5.0 * v + PH[5])
    stripe = np.abs(u) < 0.10
    r = np.where(stripe, 206, r)
    g = np.where(stripe, 92, g)
    b = np.where(stripe, 58, b)
    belt = np.abs(v - 0.12) < 0.055
    r = np.where(belt, 28, r)
    g = np.where(belt, 28, g)
    b = np.where(belt, 32, b)
    head = ((u / 0.52) ** 2 + ((v + 0.71) / 0.55) ** 2) < 1.0
    r = np.where(head, 212, r)
    g = np.where(head, 170, g)
    b = np.where(head, 138, b)
    hair = head & (v < -0.78)
    r = np.where(hair, 42, r)
    g = np.where(hair, 30, g)
    b = np.where(hair, 26, b)
    eye = (np.abs(u) > 0.10) & (np.abs(u) < 0.18) & (np.abs(v + 0.70) < 0.035)
    r = np.where(eye, 22, r)
    g = np.where(eye, 20, g)
    b = np.where(eye, 22, b)
    return np.stack([r, g, b], axis=2).astype(np.float32)


def rect_alpha(x, y, cx, cy, hw, hh):
    d = np.maximum(np.abs(x - cx) - hw, np.abs(y - cy) - hh)
    return np.clip(0.5 - d, 0.0, 1.0)


def capsule_alpha(x, y, cx, cy, hw, hh):
    yy = np.clip(y, cy - hh + hw, cy + hh - hw)
    d = np.hypot(x - cx, y - yy) - hw
    return np.clip(0.5 - d, 0.0, 1.0)


def layer_position(layer, t, width, height):
    vx, vy = VEL[layer]
    return (0.46 * width + vx * VSCALE * (width / RW) * t,
            0.55 * height + vy * VSCALE * (height / RH) * t,
            0.035 * width, 0.20 * height)


def draw_hud(img):
    """opaque, static HUD; returns its mask (the vectors/depth do not contain the HUD, like the game)"""
    mask = np.zeros((H, W), dtype=bool)

    def box(x0, y0, x1, y1, colour):
        i0, i1 = max(0, int(y0)), min(H, int(y1))
        j0, j1 = max(0, int(x0)), min(W, int(x1))
        img[i0:i1, j0:j1] = colour
        mask[i0:i1, j0:j1] = True

    box(0.020 * W, 0.030 * H, 0.220 * W, 0.078 * H, (18, 18, 24))
    box(0.025 * W, 0.037 * H, 0.190 * W, 0.071 * H, (186, 40, 40))
    for i in range(1, 6):
        box(0.025 * W + i * 0.033 * W, 0.037 * H, 0.025 * W + i * 0.033 * W + 0.002 * W, 0.071 * H, (24, 24, 30))
    box(0.025 * W, 0.030 * H, 0.220 * W, 0.034 * H, (210, 210, 210))
    # crosshair (black outline then white)
    cx, cy, arm, gap, th = 0.50 * W, 0.50 * H, 0.018 * W, 0.005 * W, 0.0022 * W
    box(cx - arm - th, cy - th, cx - gap + th, cy + th, (10, 10, 10))
    box(cx + gap - th, cy - th, cx + arm + th, cy + th, (10, 10, 10))
    box(cx - th, cy - arm - th, cx + th, cy - gap + th, (10, 10, 10))
    box(cx - th, cy + gap - th, cx + th, cy + arm + th, (10, 10, 10))
    box(cx - arm, cy - 0.5 * th, cx - gap, cy + 0.5 * th, (238, 238, 238))
    box(cx + gap, cy - 0.5 * th, cx + arm, cy + 0.5 * th, (238, 238, 238))
    box(cx - 0.5 * th, cy - arm, cx + 0.5 * th, cy - gap, (238, 238, 238))
    box(cx - 0.5 * th, cy + gap, cx + 0.5 * th, cy + arm, (238, 238, 238))
    # minimap
    mx, my, mr = 0.875 * W, 0.835 * H, 0.055 * W
    yy, xx = np.mgrid[0:H, 0:W]
    d = np.hypot(xx - mx, yy - my)
    img[d < mr] = (18, 42, 32)
    img[(d >= mr - 0.004 * W) & (d < mr)] = (152, 178, 150)
    img[d < 0.006 * W] = (214, 78, 58)
    mask |= d < mr
    # ammo blocks
    for i in range(4):
        box(0.025 * W + i * 0.018 * W, 0.93 * H, 0.025 * W + i * 0.018 * W + 0.010 * W, 0.955 * H,
            (225, 225, 225))
    return mask


def render_scene(t):
    """colour + layer id + depth at display resolution (the HUD is in the colour only)"""
    bx = xs - VEL[BG][0] * VSCALE * SX * t
    by = ys - VEL[BG][1] * VSCALE * SY * t
    img = bg_texture(bx, by)
    ids = np.zeros((H, W), dtype=np.uint8)
    z = np.full((H, W), Z[BG], dtype=np.float32)

    vx, vy = VEL[MID]
    mcx, mcy = 0.18 * W + vx * VSCALE * SX * t, 0.52 * H + vy * VSCALE * SY * t
    mhw, mhh = 0.10 * W, 0.27 * H
    alpha = rect_alpha(x4, y4, mcx, mcy, mhw, mhh)
    img = img * (1 - alpha[..., None]) + mid_texture(x4, y4, mcx, mcy, mhw, mhh) * alpha[..., None]
    take = alpha > 0.5
    ids[take] = MID
    z[take] = Z[MID]

    ccx, ccy, chw, chh = layer_position(FG, t, W, H)
    alpha = capsule_alpha(x4, y4, ccx, ccy, chw, chh)
    img = img * (1 - alpha[..., None]) + char_texture(x4, y4, ccx, ccy, chw, chh) * alpha[..., None]
    take = alpha > 0.5
    ids[take] = FG
    z[take] = Z[FG]

    hud = draw_hud(img)
    ids[hud] = HUD
    return np.clip(img, 0, 255), ids, z


def render_vectors():
    """exact motion (current -> previous, render px, fp16 like the game) and reversed-Z depth at render res"""
    m = np.empty((RH, RW, 2), dtype=np.float32)
    d = np.empty((RH, RW), dtype=np.float32)
    m[...] = (-VEL[BG][0] * VSCALE, -VEL[BG][1] * VSCALE)
    d[...] = NEAR / Z[BG]

    vx, vy = VEL[MID]
    mcx, mcy = 0.18 * RW + vx * VSCALE, 0.52 * RH + vy * VSCALE
    mhw, mhh = 0.10 * RW, 0.27 * RH
    take = rect_alpha(xr, yr, mcx, mcy, mhw, mhh) > 0.5
    m[take] = (-vx * VSCALE, -vy * VSCALE)
    d[take] = NEAR / Z[MID]

    ccx, ccy, chw, chh = layer_position(FG, 1.0, RW, RH)
    take = capsule_alpha(xr, yr, ccx, ccy, chw, chh) > 0.5
    m[take] = (-VEL[FG][0] * VSCALE, -VEL[FG][1] * VSCALE)
    d[take] = NEAR / Z[FG]

    return m.astype(np.float16).astype(np.float32), d


# ---------------- the interpolation ----------------
def bilinear(img, x, y):
    h, w = img.shape[:2]
    x = np.clip(x, 0, w - 1.001)
    y = np.clip(y, 0, h - 1.001)
    x0, y0 = np.floor(x).astype(np.int32), np.floor(y).astype(np.int32)
    fx, fy = (x - x0)[..., None], (y - y0)[..., None]
    return (img[y0, x0] * (1 - fx) * (1 - fy) + img[y0, x0 + 1] * fx * (1 - fy) +
            img[y0 + 1, x0] * (1 - fx) * fy + img[y0 + 1, x0 + 1] * fx * fy)


def nearest(img, x, y):
    h, w = img.shape[:2]
    return img[np.clip(np.rint(y).astype(np.int32), 0, h - 1), np.clip(np.rint(x).astype(np.int32), 0, w - 1)]


def metres(d):
    return np.where(d > 0, NEAR / np.maximum(d, 1e-12), 1e5)


def upsample_bilinear(field):
    xx = (np.arange(W, dtype=np.float32) + 0.5) / SX - 0.5
    yy = (np.arange(H, dtype=np.float32) + 0.5) / SY - 0.5
    return bilinear(field, xx[None, :], yy[:, None])


def upsample_nearest(field):
    xx = np.clip(np.rint((np.arange(W, dtype=np.float32) + 0.5) / SX - 0.5).astype(np.int32), 0, RW - 1)
    yy = np.clip(np.rint((np.arange(H, dtype=np.float32) + 0.5) / SY - 0.5).astype(np.int32), 0, RH - 1)
    return field[yy[:, None], xx[None, :]]


def shift(a, dy, dx):
    """3x3 neighbour with edge padding (np.roll would wrap across the frame)"""
    p = np.pad(a, ((1, 1), (1, 1)) + ((0, 0),) * (a.ndim - 2), mode="edge")
    return p[1 + dy:1 + dy + a.shape[0], 1 + dx:1 + dx + a.shape[1]]


def dilate_nearest(M, D):
    """each texel takes the motion of the nearest-depth (largest reversed-Z) texel in its 3x3"""
    best_d, best_m = D.copy(), M.copy()
    for oy in (-1, 0, 1):
        for ox in (-1, 0, 1):
            if ox == 0 and oy == 0:
                continue
            d, m = shift(D, oy, ox), shift(M, oy, ox)
            take = d > best_d
            best_d = np.where(take, d, best_d)
            best_m = np.where(take[..., None], m, best_m)
    return best_m, best_d


def scatter_to_t(M, D, t, splat=2):
    """B's texels moved to x + (1-t)M; the nearest depth wins each target texel. Returns the motion field at t,
    its depth, and the hit mask (the uncovered texels are the holes)."""
    fx = xr + (1 - t) * M[..., 0]
    fy = yr + (1 - t) * M[..., 1]
    x0, y0 = np.floor(fx), np.floor(fy)
    offs = [(x0, y0), (x0 + 1, y0), (x0, y0 + 1), (x0 + 1, y0 + 1)] if splat == 2 else [(np.rint(fx), np.rint(fy))]
    n = RH * RW
    Mt = np.zeros((n, 2), dtype=np.float32)
    Dt = np.zeros(n, dtype=np.float32)
    hit = np.zeros(n, dtype=bool)
    tx = np.concatenate([o[0].astype(np.int32).ravel() for o in offs])
    ty = np.concatenate([o[1].astype(np.int32).ravel() for o in offs])
    dd = np.tile(D.ravel(), len(offs))
    mm = np.tile(M.reshape(-1, 2), (len(offs), 1))
    ok = (tx >= 0) & (tx < RW) & (ty >= 0) & (ty < RH)
    order = np.argsort(dd[ok], kind="stable")  # far first, near last: the last write wins
    tgt = (ty[ok] * RW + tx[ok])[order]
    Mt[tgt] = mm[ok][order]
    Dt[tgt] = dd[ok][order]
    hit[tgt] = True
    return Mt.reshape(RH, RW, 2), Dt.reshape(RH, RW), hit.reshape(RH, RW)


def fill_farthest(M, D, valid):
    """fill invalid texels with the FARTHEST valid motion around them (coarse to fine), so an uncovered area takes
    the background's motion, not the occluder's; the same fill as mvfg_proto.py"""
    levels = [(M, D, valid)]
    while levels[-1][2].mean() < 1.0 and min(levels[-1][0].shape[:2]) > 4:
        m, d, v = levels[-1]
        h, w = (m.shape[0] // 2) * 2, (m.shape[1] // 2) * 2
        m, d, v = m[:h, :w], d[:h, :w], v[:h, :w]
        dd = np.where(v, d, np.inf).reshape(h // 2, 2, w // 2, 2).transpose(0, 2, 1, 3).reshape(h // 2, w // 2, 4)
        mm = m.reshape(h // 2, 2, w // 2, 2, 2).transpose(0, 2, 1, 3, 4).reshape(h // 2, w // 2, 4, 2)
        idx = np.argmin(dd, axis=2)
        vv = np.isfinite(np.take_along_axis(dd, idx[..., None], 2)[..., 0])
        levels.append((np.take_along_axis(mm, idx[..., None, None], 2)[:, :, 0],
                       np.where(vv, np.take_along_axis(dd, idx[..., None], 2)[..., 0], 0), vv))
    for i in range(len(levels) - 2, -1, -1):
        m, d, v = levels[i]
        pm, pd, pv = levels[i + 1]
        up_m = np.repeat(np.repeat(pm, 2, 0), 2, 1)
        up_d = np.repeat(np.repeat(pd, 2, 0), 2, 1)
        up_v = np.repeat(np.repeat(pv, 2, 0), 2, 1)
        h, w = m.shape[:2]
        up_m = np.pad(up_m, ((0, h - up_m.shape[0]), (0, w - up_m.shape[1]), (0, 0)), mode="edge")
        up_d = np.pad(up_d, ((0, h - up_d.shape[0]), (0, w - up_d.shape[1])), mode="edge")
        up_v = np.pad(up_v, ((0, h - up_v.shape[0]), (0, w - up_v.shape[1])), mode="edge")
        fill = ~v & up_v
        levels[i] = (np.where(fill[..., None], up_m, m), np.where(fill, up_d, d), v | fill)
    return levels[0]


def method_naive(A, B, Mdisp, t):
    qax, qay = x4 + t * SX * Mdisp[..., 0], y4 + t * SY * Mdisp[..., 1]
    qbx, qby = x4 - (1 - t) * SX * Mdisp[..., 0], y4 - (1 - t) * SY * Mdisp[..., 1]
    return bilinear(A, qax, qay) * (1 - t) + bilinear(B, qbx, qby) * t


def method_mvfg(A, B, M, D, Mdisp, t):
    """design option B; A = t=0, B = t=1, M is B's current->previous motion (render px), D reversed-Z"""
    Md, Dd = dilate_nearest(M, D)
    Mt, Dt, hit = scatter_to_t(Md, Dd, t)
    holes = ~hit
    Mt, Dt, _ = fill_farthest(Mt, Dt, hit)
    Mt4, Dt4 = upsample_bilinear(Mt), upsample_nearest(Dt)
    hole4 = upsample_nearest(holes.astype(np.float32)) > 0.5
    qax, qay = x4 + t * SX * Mt4[..., 0], y4 + t * SY * Mt4[..., 1]
    qbx, qby = x4 - (1 - t) * SX * Mt4[..., 0], y4 - (1 - t) * SY * Mt4[..., 1]
    cA, cB = bilinear(A, qax, qay), bilinear(B, qbx, qby)
    z_point = metres(Dt4)
    zA = metres(nearest(D, qax / SX, qay / SY))
    # two-sided: A must show the same surface, not something nearer (the ghost) or farther (the trailing edge)
    visA = (zA > z_point * 0.90 - 0.15) & (zA < z_point * 1.25 + 0.25)
    inA = (qax >= 0) & (qax <= W - 1) & (qay >= 0) & (qay <= H - 1)
    inB = (qbx >= 0) & (qbx <= W - 1) & (qby >= 0) & (qby <= H - 1)
    visA &= inA
    visB = ~hole4 & inB
    wA = np.where(visA & visB, 1 - t, np.where(visA, 1.0, np.where(visB, 0.0, 1 - t)))
    out = cA * wA[..., None] + cB * (1 - wA)[..., None]
    # the HUD: identical in A and B at the same place while the vectors say the scene moved -> keep it in place
    static = (np.abs(A - B).max(axis=2) < 3) & (np.hypot(Mdisp[..., 0], Mdisp[..., 1]) > 2)
    out = np.where(static[..., None], (A + B) / 2, out)
    stats = {"holes_%": float(holes.mean() * 100), "static_%": float(static.mean() * 100),
             "A_hidden_%": float((~visA).mean() * 100)}
    debug = np.stack([hole4 * 255.0, visA * 255.0,
                      np.clip(np.hypot(Mdisp[..., 0], Mdisp[..., 1]) * 2, 0, 255)], axis=2)
    return np.clip(out, 0, 255), stats, debug


# ---------------- scoring ----------------
def luma(img):
    return img[..., 0] * 0.2126 + img[..., 1] * 0.7152 + img[..., 2] * 0.0722


def depth_band(z, radius):
    """a square band of `radius` display pixels around log-depth steps > 1.4x (the character and pillar outlines)"""
    z = np.log(np.maximum(z, 1e-6))
    gx = np.abs(np.diff(z, axis=1, append=z[:, -1:]))
    gy = np.abs(np.diff(z, axis=0, append=z[-1:, :]))
    band = (gx > 0.35) | (gy > 0.35)
    for _ in range(radius):
        band = band | np.roll(band, 1, 0) | np.roll(band, -1, 0) | np.roll(band, 1, 1) | np.roll(band, -1, 1)
    return band


def score(out, truth, masks):
    err = np.abs(luma(out) - luma(truth))
    inner = masks["inner"]
    mse = float(np.mean((out[inner] - truth[inner]) ** 2))
    r = {"mae": float(err[inner].mean()), "psnr": float(10 * np.log10(255 ** 2 / max(mse, 1e-9)))}
    r["scene_mae"] = float(err[inner & masks["scene"]].mean())
    r["hud_mae"] = float(err[inner & masks["hud"]].mean())
    r["edge_mae"] = float(err[inner & masks["edge"]].mean())
    rev = inner & masks["revealed"]
    r["revealed_mae"] = float(err[rev].mean()) if rev.any() else float("nan")
    r["revealed_bad_%"] = float((err[rev] > 24).mean() * 100) if rev.any() else float("nan")
    occ = inner & masks["occluded"]
    r["occluded_mae"] = float(err[occ].mean()) if occ.any() else float("nan")
    return r


def main():
    report = []

    def say(s=""):
        print(s)
        report.append(s)

    say(f"MVFG synthetic benchmark: {W}x{H} colour, {RW}x{RH} vectors (x{SX:.2f}), seed {a.seed}")
    say(f"velocity (render px/frame at {int(W0)}): " +
        ", ".join(f"{n}={VEL[n][0]:.0f},{VEL[n][1]:.0f}" for n in (BG, MID, FG)) +
        f" -> {VEL[BG][0] * VSCALE * SX:.1f} px/frame background at this size")
    A, idA, zA = render_scene(0.0)
    B, _, _ = render_scene(1.0)
    M, D = render_vectors()
    Mdisp = upsample_bilinear(M)
    say(f"scene: {np.mean(idA == HUD) * 100:.1f}% HUD, {np.mean(idA == FG) * 100:.1f}% character, "
        f"{np.mean(idA == MID) * 100:.1f}% pillar; vectors fp16")
    say(f"motion magnitude: p50 {np.median(np.hypot(M[..., 0], M[..., 1])) * SX:.0f} px, "
        f"p99 {np.percentile(np.hypot(M[..., 0], M[..., 1]) * SX, 99):.0f} px (display)")

    all_metrics = {"scene": {"width": W, "height": H, "render": [RW, RH], "scale": SX, "seed": a.seed,
                             "vel_render_px": {str(k): list(v) for k, v in VEL.items()},
                             "depth_m": {str(k): v for k, v in Z.items()}}, "frames": {}}
    border = max(4, W // 240)
    inner = np.zeros((H, W), dtype=bool)
    inner[border:H - border, border:W - border] = True
    sheet_rows = []

    for t in a.t:
        if not 0.0 <= t <= 1.0:
            raise SystemExit("--t must be within [0, 1]")
        truth, idT, zT = render_scene(t)
        hud = idT == HUD
        scene = ~hud
        revealed = scene & (idA != HUD) & (zT > zA * 1.3) & (zT - zA > 1.0)
        occluded = scene & (idA != HUD) & (zA > zT * 1.3) & (zA - zT > 1.0)
        band_px = max(4, round(0.0125 * W))
        edge = depth_band(zT, band_px) & scene & inner
        masks = {"inner": inner, "scene": scene, "hud": hud, "edge": edge, "revealed": revealed,
                 "occluded": occluded}
        results = {"blend": (A + B) / 2, "naive": method_naive(A, B, Mdisp, t)}
        mv, stats, debug = method_mvfg(A, B, M, D, Mdisp, t)
        results["mvfg"] = mv
        scores = {name: score(img, truth, masks) for name, img in results.items()}

        say(f"\n== t={t:.3f} ==  {np.mean(edge[inner]) * 100:.1f}% within {band_px} px of a depth edge, "
            f"{np.mean(revealed[inner]) * 100:.2f}% newly revealed")
        say("  method   MAE  scene  hud   edge  revealed  bad%  occluded  PSNR")
        for name, s in scores.items():
            say(f"  {name:7s} {s['mae']:5.2f} {s['scene_mae']:5.2f} {s['hud_mae']:5.2f} "
                f"{s['edge_mae']:5.2f} {s['revealed_mae']:8.2f} {s['revealed_bad_%']:5.1f} "
                f"{s['occluded_mae']:8.2f} {s['psnr']:5.2f}")
        say(f"  mvfg: holes {stats['holes_%']:.2f}%, static {stats['static_%']:.2f}%, "
            f"A hidden {stats['A_hidden_%']:.2f}%")

        key = f"t={t:.6f}"
        all_metrics["frames"][key] = {"methods": scores, "mvfg_stats": stats,
                                      "masks": {"edge_px": int(edge.sum()), "revealed_px": int(revealed.sum()),
                                                "occluded_px": int(occluded.sum())}}

        if not a.no_save:
            ccx, ccy, _, _ = layer_position(FG, t, W, H)
            cw, ch = int(0.19 * W), int(0.24 * H)
            x0 = int(np.clip(ccx - cw / 2, 0, W - cw))
            y0 = int(np.clip(ccy - ch / 2, 0, H - ch))
            crop = (slice(y0, y0 + ch), slice(x0, x0 + cw))
            tiles = [("truth", truth), ("blend", results["blend"]), ("naive", results["naive"]),
                     ("mvfg", results["mvfg"]), ("error-x3", np.abs(results["mvfg"] - truth) * 3)]
            cropped = []
            for name, img in tiles:
                u8 = np.clip(img[crop], 0, 255).astype(np.uint8)
                Image.fromarray(u8).save(os.path.join(out, f"t{t:.2f}-{name}.png"))
                cropped.append((name, u8))
            Image.fromarray(np.clip(debug[crop], 0, 255).astype(np.uint8)).save(
                os.path.join(out, f"t{t:.2f}-debug.png"))
            sheet_rows.append((t, cropped))

    if not a.no_save and sheet_rows:
        # contact sheet: one row per t, truth / blend / naive / mvfg / error
        tw, th = 320, 240
        sheet = Image.new("RGB", (5 * tw, len(sheet_rows) * (th + 20)), (0, 0, 0))
        dr = ImageDraw.Draw(sheet)
        for r, (t, tiles) in enumerate(sheet_rows):
            for i, (name, u8) in enumerate(tiles):
                tile = Image.fromarray(u8).resize((tw, th))
                sheet.paste(tile, (i * tw, r * (th + 20) + 20))
                dr.text((i * tw + 6, r * (th + 20) + 4), f"t={t:.2f} {name}", fill=(255, 255, 0))
        sheet.save(os.path.join(out, "sheet.png"))

    if a.json:
        print(json.dumps(all_metrics, indent=1))
    say(f"\nwrote {out}")
    with open(os.path.join(out, "metrics.json"), "w") as f:
        json.dump(all_metrics, f, indent=1)
    with open(os.path.join(out, "report.txt"), "w") as f:
        f.write("\n".join(report) + "\n")


if __name__ == "__main__":
    main()
