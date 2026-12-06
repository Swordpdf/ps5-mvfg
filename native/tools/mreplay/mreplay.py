"""MOTION replay on the PC: run mvfg.comp (passes 1-6, 10) on calibration captures and score the generated frame.

The ground-truth test: three consecutive real frames F0 F1 F2 (mkdir /data/ps5-mv-calib, CAL_N = 3). MOTION generates
the frame half-way between F0 and F2 - with F2's motion to F0 composed from the game's two one-frame vectors - and is
scored against F1, the real frame that was really there. HUD areas are left out of the score (no HUD rules here).

  python mreplay.py prep <cal-dir>            -> <cal-dir>/gt (F0 -> F2, truth F1) and <cal-dir>/pair (F0 -> F1)
  python mreplay.py build [<out>] [" -DX=1"]  shaders from the live mvfg.comp into native/tools/mreplay/<out>
  python mreplay.py run <cal-dir> [--spv <out>] [--tag x] [--hud 0] [--dump]   generate + score (gt), PNGs

Two things the captures need (both measured, README.md): slot k's vectors and depth are frame k+1's (mvcalib.inc), and
F1 is scored at its real time between F0 and F2 (t_true.txt), not at 0.5 - frames are not evenly spaced in a turn.
"""
import argparse, glob, os, re, subprocess, sys
import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
IMAGE = os.environ.get("MREPLAY_IMAGE", "mvfg-mreplay")

W4, H4 = 3840, 2160


def _dtx(x):  # replay.py's 64KB_R_X detile (ps5vk_detile.h)
    x &= 127
    return ((x << 2) & 0x0C) ^ ((x << 5) & 0x380) ^ ((x << 4) & 0x400) ^ ((x << 6) & 0x800) ^ ((x << 9) & 0xA000)


def _dty(y):
    y &= 127
    return ((y << 4) & 0x70) ^ ((y << 5) & 0xF00) ^ ((y << 9) & 0x1000) ^ ((y << 8) & 0x4000)


_xs, _ys = np.arange(W4), np.arange(H4)
_IDX = (((_ys >> 7)[:, None] * (W4 // 128) * 65536 + (_xs >> 7)[None, :] * 65536 +
         (np.array([_dtx(x) for x in range(128)])[_xs & 127][None, :] ^
          np.array([_dty(y) for y in range(128)])[_ys & 127][:, None])) >> 2)


def detile(raw):
    return np.frombuffer(raw, dtype=np.uint32)[_IDX]


def cal_frames(d):
    rows = []
    for line in open(os.path.join(d, "ps5-cal-index.txt")):
        m = re.match(r"(\d+) seq (\d+) ran 1 size (\d+)x(\d+) hdr (\d)", line)
        if m:
            rows.append(tuple(int(x) for x in m.groups()))
    return rows  # (slot, seq, w, h, hdr)


def load(d, slot, seq, w, h):
    s = np.fromfile(os.path.join(d, f"ps5-cal-mv-{slot}-{seq}.bin"), np.uint32).reshape(h, w, 2)
    mv = s[..., 0].copy().view(np.float16).reshape(h, w, 2).astype(np.float32)
    dep = s[..., 1].copy().view(np.float32)
    words = detile(open(os.path.join(d, f"ps5-cal-frame-{slot}-{seq}.raw"), "rb").read())
    return mv, dep, np.ascontiguousarray(words)


def pack(mv, dep):
    h, w = dep.shape
    out = np.empty((h, w, 2), np.uint32)
    out[..., 0] = mv.astype(np.float16).view(np.uint32).reshape(h, w)
    out[..., 1] = dep.view(np.uint32)
    return out


def sample_nearest(a, x, y):
    h, w = a.shape[:2]
    xi = np.clip(np.floor(x).astype(int), 0, w - 1)
    yi = np.clip(np.floor(y).astype(int), 0, h - 1)
    return a[yi, xi]


def splat_prev(m1, d1):
    """F0's depth and motion from F1's: each F1 texel lands at p + m1 in F0, the nearest (larger reversed-Z) wins;
    the gaps take the nearest filled texel. Motion F0 -> F(-1) taken as F1's (steady camera over one frame)."""
    h, w = d1.shape
    ys, xs = np.mgrid[0:h, 0:w]
    tx = np.floor(xs + 0.5 + m1[..., 0]).astype(int)
    ty = np.floor(ys + 0.5 + m1[..., 1]).astype(int)
    ok = (tx >= 0) & (ty >= 0) & (tx < w) & (ty < h)
    order = np.argsort(d1[ok], kind="stable")  # farthest first, so the nearest is written last
    i = (ty[ok] * w + tx[ok])[order]
    d0 = np.full(h * w, -1.0, np.float32)
    m0 = np.zeros((h * w, 2), np.float32)
    d0[i] = d1[ok][order]
    m0[i] = m1[ok][order]
    d0 = d0.reshape(h, w); m0 = m0.reshape(h, w, 2)
    for _ in range(64):
        hole = d0 < 0
        if not hole.any():
            break
        for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
            sd = np.roll(d0, (dy, dx), (0, 1)); sm = np.roll(m0, (dy, dx), (0, 1))
            take = hole & (sd >= 0)
            d0[take] = sd[take]; m0[take] = sm[take]
            hole = d0 < 0
    d0[d0 < 0] = 0.0
    return m0, d0


def cmd_prep(a):
    rows = cal_frames(a.dir)
    if len(rows) < 3:
        sys.exit("need 3 consecutive frames")
    (s0, q0, w, h, hdr), (s1, q1, _, _, _), (s2, q2, _, _, _) = rows[:3]
    if hdr:
        sys.exit("HDR captures: not supported here yet")
    # mvcalib.inc: the chain recorded for frame k runs at frame k+1's flip, so slot k's vectors + depth are frame
    # k+1's (checked on fast2: F0->F1 warps best with slot 0's vectors, MAE 4.1 against 6.2 with slot 1's).
    # So F1 = slot 0's, F2 = slot 1's; F0's own depth and motion are not in the set - built by splatting F1's.
    m1, d1, _ = load(a.dir, s0, q0, w, h)
    m2, d2, _ = load(a.dir, s1, q1, w, h)
    f0 = load(a.dir, s0, q0, w, h)[2]
    f1 = load(a.dir, s1, q1, w, h)[2]
    f2 = load(a.dir, s2, q2, w, h)[2]
    ys, xs = np.mgrid[0:h, 0:w].astype(np.float32) + 0.5
    # F2 -> F0: m2 to F1, then F1's own vector from where that lands
    m21 = sample_nearest(m1, xs + m2[..., 0], ys + m2[..., 1])
    m20 = m2 + m21
    m0, d0 = splat_prev(m1, d1)
    sp = np.linalg.norm(m20, axis=2)
    # F1's real place in time between F0 (t 0) and F2 (t 1): the frames are not evenly spaced in a turn
    mv = sp > 2.0
    tt = float(np.median(np.linalg.norm(m21, axis=2)[mv] / sp[mv])) if mv.any() else 0.5
    # A's own motion over one span of the same length as B's (F2 -> F0): F0's one-frame vector (F1's, splatted)
    # covers tt of it. On the console A's and B's vectors are each one real frame.
    for name, A, B, mA, dA, mB, dB in (("gt", f0, f2, m0 / max(tt, 0.2), d0, m20, d2), ("pair", f0, f1, m0, d0, m1, d1)):
        o = os.path.join(a.dir, name)
        os.makedirs(o, exist_ok=True)
        A.tofile(os.path.join(o, "A.words"))
        B.tofile(os.path.join(o, "B.words"))
        pack(mA, dA).tofile(os.path.join(o, "A.snap"))
        pack(mB, dB).tofile(os.path.join(o, "B.snap"))
        open(os.path.join(o, "params.txt"), "w").write(f"{w} {h}\n")
    f1.tofile(os.path.join(a.dir, "gt", "T.words"))
    for nm, fr in (("F0", f0), ("F1", f1), ("F2", f2)):
        Image.fromarray(rgb(fr)).resize((1920, 1080)).save(os.path.join(a.dir, nm + ".png"))
    open(os.path.join(a.dir, "gt", "t_true.txt"), "w").write(f"{tt:.4f}\n")
    print(f"prepared {a.dir}: {w}x{h}, frames {q0} {q1} {q2}, F2->F0 motion median {np.median(sp):.1f} render px, "
          f"90th pct {np.percentile(sp, 90):.1f}, F1 at t {tt:.3f}")


def rgb(words):
    return np.stack([((words >> s) & 255).astype(np.uint8) for s in (0, 8, 16)], -1)


def docker(cmd):
    r = subprocess.run(["docker", "run", "--rm", "-v", f"{REPO}:/repo", "-w", "/repo", IMAGE, "bash", "-c", cmd],
                       capture_output=True, text=True, env={**os.environ, "MSYS_NO_PATHCONV": "1"})
    return r


def cmd_build(a):
    defs = a.defs or ""
    r = docker(f"tr -d '\\r' < native/tools/mreplay/build.sh > /tmp/b.sh && MREPLAY_REPO=/repo OUT={a.out} MVFG_DEFS='{defs}' bash /tmp/b.sh")
    sys.stdout.write(r.stdout[-2000:] + r.stderr[-2000:])
    if r.returncode:
        sys.exit(r.returncode)


def score_mask():
    m = np.ones((H4, W4), bool)
    m[:300, :] = False               # top HUD band (bars, compass, money)
    m[1550:, :900] = False           # minimap corner
    m[1900:, 3000:] = False          # bottom-right prompts
    return m


def cmd_run(a):
    d = a.dir
    rel = os.path.relpath(d, REPO).replace("\\", "/")
    if rel.startswith(".."):
        sys.exit("the set must be inside the repo (e.g. native/m3b3/runs/<name>): it is mounted at /repo")
    tag = a.tag
    case = a.case
    out = f"/repo/{rel}/{case}/gen-{tag}.raw"
    if a.t == "true":  # F1's real time (prep), else 0.5
        tf = os.path.join(d, "gt", "t_true.txt")
        a.t = open(tf).read().strip() if os.path.exists(tf) else "0.5"
    dump = "MR_DUMP=1 " if a.dump else ""
    r = docker(f"{dump}{a.env} native/tools/mreplay/mreplay /repo/{rel}/{case} native/tools/mreplay/{a.spv} {out} {a.t} {a.hud}")
    if r.returncode:
        sys.exit(r.stderr)
    G = rgb(np.fromfile(os.path.join(d, case, f"gen-{tag}.raw"), np.uint32).reshape(H4, W4)).astype(np.int16)
    if case != "gt":
        Image.fromarray(G.astype(np.uint8)).resize((1920, 1080)).save(os.path.join(d, case, f"gen-{tag}.png"))
        print("written", case, tag)
        return
    T = rgb(np.fromfile(os.path.join(d, "gt", "T.words"), np.uint32).reshape(H4, W4)).astype(np.int16)
    A = rgb(np.fromfile(os.path.join(d, "gt", "A.words"), np.uint32).reshape(H4, W4)).astype(np.int16)
    B = rgb(np.fromfile(os.path.join(d, "gt", "B.words"), np.uint32).reshape(H4, W4)).astype(np.int16)
    m = score_mask()
    def st(X):
        e = np.abs(X - T).max(2)[m]
        mse = ((X - T).astype(np.float32) ** 2).mean(2)[m].mean()
        return e.mean(), 10 * np.log10(255 ** 2 / max(mse, 1e-6)), (e > 48).mean() * 100
    for nm, X in ((f"MOTION {tag}", G), ("nearest real (A)", A), ("blend A+B", (A + B) // 2)):
        mae, psnr, bad = st(X)
        print(f"{nm:22s} MAE {mae:6.2f}  PSNR {psnr:6.2f} dB  gross errors (>48) {bad:6.3f} %")
    E = np.abs(G - T).max(2).astype(np.float32)
    E[~m] = 0
    Image.fromarray(np.clip(E * 3, 0, 255).astype(np.uint8)).resize((1920, 1080)).save(os.path.join(d, "gt", f"err-{tag}.png"))
    Image.fromarray(G.astype(np.uint8)).resize((1920, 1080)).save(os.path.join(d, "gt", f"gen-{tag}.png"))
    # dark speckles: generated pixel much darker than both truth and its 5x5 neighbourhood median
    lum = G.mean(2)
    tl = T.mean(2)
    dark = (tl - lum > 60) & m
    print(f"{'':22s} dark-speckle pixels {dark.mean() * 100:.3f} %")


ap = argparse.ArgumentParser()
sub = ap.add_subparsers(dest="cmd", required=True)
p = sub.add_parser("prep"); p.add_argument("dir")
p = sub.add_parser("build"); p.add_argument("out", nargs="?", default="build"); p.add_argument("defs", nargs="?", default="")
p = sub.add_parser("run"); p.add_argument("dir"); p.add_argument("--spv", default="build"); p.add_argument("--tag", default="base")
p.add_argument("--hud", default="0"); p.add_argument("--t", default="true"); p.add_argument("--case", default="gt")
p.add_argument("--env", default=""); p.add_argument("--dump", action="store_true")
a = ap.parse_args()
{"prep": cmd_prep, "build": cmd_build, "run": cmd_run}[a.cmd](a)
