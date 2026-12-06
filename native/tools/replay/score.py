"""Score MOTION (mvfg.comp) on the replay captures: several shader variants side by side, on every set at once.

  python -I native/tools/replay/score.py truth <out-dir> <name>=<mvfg.comp | tree>[:<flags>] ... [-- <set> ...]
  python -I native/tools/replay/score.py pairs <out-dir> <name>=<mvfg.comp | tree>[:<flags>] ... [-- <set> ...]

A variant is a mvfg.comp ("tree" = this tree's) and hud_mask bits (hex) OR'd into the console's defaults, as with
replay.py run --motion --comp --flags. The sets are replay captures (replay.py capture; native/m3b3/runs/replay-<set>/);
with none named, all of them. Each replay runs lavapipe on one thread (LP_NUM_THREADS=1): pass 10 reads and writes the
level-0 motion image in the same dispatch, so on several threads two runs of the same input differ by thousands of
pixels. --jobs replays that many sets at a time instead (default 3).

truth  For sets of three frames F0 F1 F2 (a console with room for three capture slots). MOTION makes the frame between
       F0 and F2, and it is scored against F1, the real frame that was there. As in mreplay (#213): F2's motion to F0 is
       composed from the game's two one-frame vectors (F2's own, then F1's from where that lands), and the frame is
       made at F1's real time between F0 and F2, measured on those vectors - the frames are not evenly spaced.
       F0's own vectors are stretched to the same span. --doubled: vectors doubled and t = 0.5 instead - cruder,
       but B's texels then land exactly where F1 has them and the resolve shows B's side, as at 30 -> 60 on the
       console (under t = 0.5 it shows A's). README.md says what each of the two tests scores.
       Per variant, on the near ground (the lower 3/5 of the screen) and on the whole screen, HUD areas left out:
         err8   the error of the mean luminance of 8x8 blocks (structure and lighting: a doubled edge, a shadow that
                moved; blind to grain and to a texture one pixel off)
         gross  the share of 8x8 blocks whose mean is more than 16 levels off (%)
         err1   the mean absolute luminance error, pixel by pixel (sees any texture shift)
         dark   the share of pixels more than 60 levels darker than the real frame (%; #213's dark dots)
       and, for scale, err8 of two frames that need no generator: the nearer real frame, and the blend of F0 and F2.
       It is a harder test than the console: the motion between F0 and F2 is twice a frame's.
pairs  Every pair of consecutive frames of every set, at the real speed and t = 0.5, as on the console. There is no
       real frame to compare with, so it counts what can be counted without one, on the near ground:
         isolated  pixels more than 32 levels off all four neighbours, per megapixel (grain, speckle; the real frame
                   B's own count is given beside it)
         held      the share of the moving ground that is shown as the real frame B, to one level (%)
         diff      the share of pixels more than 24 levels off the first variant's (%)

Both write <out-dir>/scores.csv and one sheet a set (truth) or a pair (pairs): the lower 3/5 of each variant's frame,
then the real frame; under them, for truth, 8x8 error maps (6 x the error).
"""
import argparse
import concurrent.futures as cf
import csv
import glob
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import replay  # noqa: E402

np, Image = replay.np, replay.Image
W4, H4 = replay.W4, replay.H4
TMP = f"{replay.BUILD}/score-tmp"  # under the repository, so the Docker image sees it too
HUD = ((0, 0, W4, 300), (0, 1550, 900, H4), (3000, 1900, W4, H4))  # x0, y0, x1, y1 (4K px): bars, minimap, prompts
NEAR_Y = H4 * 2 // 5


# ---------------------------------------------------------------- sets and frames
def set_rows(d):
    """a capture's slots: (slot, seq, {ran, size, hdr, frame}); empty if the slots are not consecutive frames"""
    rows = []
    for ln in open(os.path.join(d, "index.txt")).read().splitlines():
        t = ln.split()
        if len(t) > 12 and t[1] == "seq":
            rows.append((int(t[0]), int(t[2]), dict(zip(t[3:12:2], t[4:13:2]))))
    if any("frame" not in r[2] or int(r[2]["frame"]) != r[1] + 1 for r in rows):
        return []
    return rows if all(b[1] == a[1] + 1 for a, b in zip(rows, rows[1:])) else []


def find_sets(names, slots):
    """the sets to score: every one, or those named (a full name, or the start of one up to a '-': "c12" for
    "c12-night"); only complete sets with enough consecutive frames"""
    every = {os.path.basename(d)[7:]: d for d in sorted(glob.glob(os.path.join(replay.RUNS, "replay-*")))}
    wanted = [n for n in every if not names or n in names
              or any(n.startswith(s + "-") for s in names if s not in every)]
    out = []
    for n in wanted:
        d = every[n]
        if not os.path.exists(os.path.join(d, "index.txt")):
            continue
        rows = set_rows(d)
        files = [os.path.join(d, f"ps5-cal-{k}-{s}-{q}.{e}") for s, q, _ in rows for k, e in (("mv", "bin"), ("frame", "raw"))]
        if len(rows) >= slots and all(os.path.exists(f) for f in files):
            out.append(d)
        elif names:
            print(f"{n}: left out ({len(rows)} consecutive frames, or files missing)", flush=True)
    return out


def load_slot(d, row):
    """a slot's motion words, depth words (render size) and frame words (4K)"""
    s, q, info = row
    w, h = map(int, info["size"].split("x"))
    mv = np.fromfile(os.path.join(d, f"ps5-cal-mv-{s}-{q}.bin"), np.uint32)
    words = np.ascontiguousarray(replay.detile(open(os.path.join(d, f"ps5-cal-frame-{s}-{q}.raw"), "rb").read()))
    return mv[0::2].reshape(h, w), mv[1::2].reshape(h, w), words


def unpack(mw):
    return ((mw & 0xffff).astype(np.uint16).view(np.float16).astype(np.float32),
            (mw >> 16).astype(np.uint16).view(np.float16).astype(np.float32))


def pack(x, y):
    x = np.clip(x, -60000, 60000).astype(np.float16).view(np.uint16).astype(np.uint32)
    y = np.clip(y, -60000, 60000).astype(np.float16).view(np.uint16).astype(np.uint32)
    return x | (y << 16)


def scaled(mw, k):
    x, y = unpack(mw)
    ok = np.isfinite(x) & np.isfinite(y)
    return np.where(ok, pack(np.where(ok, x, 0) * k, np.where(ok, y, 0) * k), mw)


def compose(m2w, m1w):
    """F2's motion to F0 from the two one-frame vectors (the game's motion points from a frame to the one before, in
    render pixels): F2's own, then F1's from where that lands. Also F1's time between F0 (0) and F2 (1): the median
    share of the composed motion that F1's vector covers, over the texels that move."""
    h, w = m2w.shape
    x2, y2 = unpack(m2w)
    x1, y1 = unpack(m1w)
    fin = np.isfinite(x2) & np.isfinite(y2)
    x2, y2 = np.where(fin, x2, 0), np.where(fin, y2, 0)
    ys, xs = np.mgrid[0:h, 0:w]
    qx = np.floor(xs + 0.5 + x2).astype(np.int64)
    qy = np.floor(ys + 0.5 + y2).astype(np.int64)
    inside = fin & (qx >= 0) & (qx < w) & (qy >= 0) & (qy < h)
    ax, ay = x1[qy.clip(0, h - 1), qx.clip(0, w - 1)], y1[qy.clip(0, h - 1), qx.clip(0, w - 1)]
    inside &= np.isfinite(ax) & np.isfinite(ay)
    ax, ay = np.where(inside, ax, 0), np.where(inside, ay, 0)
    span = np.hypot(x2 + ax, y2 + ay)
    moving = inside & (span > 2.0)
    t = float(np.median(np.hypot(ax, ay)[moving] / span[moving])) if moving.sum() > h * w // 100 else 0.5
    rest = 1.0 / max(1.0 - t, 0.2)  # where F2's vector leaves F1: the same speed over the whole span
    out = pack(np.where(inside, x2 + ax, x2 * rest), np.where(inside, y2 + ay, y2 * rest))
    return np.where(fin, out, m2w), t


def luma(a):
    a = a.astype(np.float32)
    return a[..., 0] * 0.299 + a[..., 1] * 0.587 + a[..., 2] * 0.114


def blocks(e):
    return e.reshape(H4 // 8, 8, W4 // 8, 8).mean((1, 3))


def zones():
    """whole screen and near ground, HUD areas left out: per pixel, and per 8x8 block (blocks wholly inside)"""
    ok = np.ones((H4, W4), bool)
    for x0, y0, x1, y1 in HUD:
        ok[y0:y1, x0:x1] = False
    near = ok.copy()
    near[:NEAR_Y] = False
    return {"near": near, "all": ok}, {"near": blocks(near.astype(np.float32)) == 1.0, "all": blocks(ok.astype(np.float32)) == 1.0}


def speed(mw, w, h):
    """the scroll at the bottom of the screen: the median vector length of a strip there, in 4K px a frame"""
    x, y = unpack(mw[h * 9 // 10: h * 19 // 20, w * 2 // 5: w * 3 // 5])
    return float(np.nanmedian(np.hypot(x, y))) * W4 / w


def write_inputs(tmp, w, h, frame, hdr, a, b):
    os.makedirs(tmp, exist_ok=True)
    for tag, (mv, depth, words) in (("A", a), ("B", b)):
        np.ascontiguousarray(mv).tofile(os.path.join(tmp, f"{tag}.mv"))
        np.ascontiguousarray(depth).tofile(os.path.join(tmp, f"{tag}.depth"))
        words.tofile(os.path.join(tmp, f"{tag}.words"))
    open(os.path.join(tmp, "params.txt"), "w").write(f"{w} {h} {w} {h} {frame} {hdr}\n")


def generate(rel, spv, flags, t, hdr):
    out = f"{rel}/out.raw"
    r = replay.docker(f"{replay.BUILD}/replay_mvfg", rel, spv, out, flags, "0", f"{t:.4f}", env={"LP_NUM_THREADS": "1"})
    if r.returncode:
        raise RuntimeError(r.stderr[-400:])
    path = os.path.join(replay.REPO, out)
    g = replay.to_rgb(np.fromfile(path, np.uint32).reshape(H4, W4), hdr)
    os.remove(path)
    return g


def sheet(path, frames, maps=None):
    gap = np.full((H4 - NEAR_Y, 12, 3), 255, np.uint8)
    top = np.concatenate(sum([[f[NEAR_Y:], gap] for f in frames], [])[:-1], 1)
    top = np.asarray(Image.fromarray(top).resize((top.shape[1] // 4, top.shape[0] // 4), Image.LANCZOS))
    if maps:
        mg = np.full((maps[0].shape[0] - NEAR_Y // 4, 3), 255, np.uint8)
        bot = np.stack([np.concatenate(sum([[m[NEAR_Y // 4:], mg] for m in maps], [])[:-1], 1)] * 3, -1)
        bot = np.pad(bot, ((0, 0), (0, max(0, top.shape[1] - bot.shape[1])), (0, 0)), constant_values=255)[:, :top.shape[1]]
        top = np.concatenate([top, np.full((6, top.shape[1], 3), 255, np.uint8), bot], 0)
    Image.fromarray(top).save(path, quality=88)


# ---------------------------------------------------------------- truth: F0 + F2 -> F1
def truth_job(job):
    d, variants, out, doubled = job
    name = os.path.basename(d)[7:]
    rows = set_rows(d)[:3]
    sizes = {r[2]["size"] for r in rows}
    if len(sizes) != 1:
        return {"set": name, "skipped": f"the render size changes inside the set ({' '.join(sorted(sizes))})"}
    w, h = map(int, rows[0][2]["size"].split("x"))
    hdr = int(rows[0][2]["hdr"])
    (m0, d0, f0), (m1, _, f1), (m2, d2, f2) = (load_slot(d, r) for r in rows)
    if doubled:
        t, ma, mb = 0.5, scaled(m0, 2.0), scaled(m2, 2.0)
    else:
        mb, t = compose(m2, m1)
        ma = scaled(m0, 1.0 / max(t, 0.2))  # F0's one-frame vector over a span of the same length
    rel = f"{TMP}/{os.getpid()}-{name}"
    tmp = os.path.join(replay.REPO, rel)
    try:
        write_inputs(tmp, w, h, int(rows[0][2]["frame"]), hdr, (ma, d0, f0), (mb, d2, f2))
        pix, blk = zones()
        truth, a, b = (replay.to_rgb(f, hdr) for f in (f1, f0, f2))
        lt = luma(truth)
        bt = blocks(lt)
        row = {"set": name, "px_per_frame": round(speed(m2, w, h)), "t": round(t, 3)}
        near_real = a if t < 0.5 else b
        blend = ((a.astype(np.uint16) + b.astype(np.uint16)) // 2).astype(np.uint8)
        for bn, f in (("nearest", near_real), ("blend", blend)):
            e = np.abs(blocks(luma(f)) - bt)
            for zn in ("near", "all"):
                row[f"err8_{zn}_{bn}"] = float(e[blk[zn]].mean())
        gens, maps = [], []
        for vn, spv, flags in variants:
            g = generate(rel, spv, flags, t, hdr)
            lg = luma(g)
            e8 = np.abs(blocks(lg) - bt)
            e1 = np.abs(lg - lt)
            dark = (lt - lg) > 60.0
            for zn in ("near", "all"):
                row[f"err8_{zn}_{vn}"] = float(e8[blk[zn]].mean())
                row[f"gross_{zn}_{vn}"] = float(100.0 * (e8[blk[zn]] > 16.0).mean())
                row[f"err1_{zn}_{vn}"] = float(e1[pix[zn]].mean())
                row[f"dark_{zn}_{vn}"] = float(100.0 * dark[pix[zn]].mean())
            gens.append(g)
            maps.append(np.repeat(np.repeat(np.clip(e8 * 6, 0, 255).astype(np.uint8), 2, 0), 2, 1))
        sheet(os.path.join(out, f"{name}.jpg"), gens + [truth], maps)
        return row
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


# ---------------------------------------------------------------- pairs: every A -> B at the real speed
def isolated(img, zone):
    lum = (img[..., 0].astype(np.int16) * 3 + img[..., 1].astype(np.int16) * 6 + img[..., 2].astype(np.int16)) // 10
    c = lum[1:-1, 1:-1]
    iso = ((np.abs(c - lum[:-2, 1:-1]) > 32) & (np.abs(c - lum[2:, 1:-1]) > 32)
           & (np.abs(c - lum[1:-1, :-2]) > 32) & (np.abs(c - lum[1:-1, 2:]) > 32))
    z = zone[1:-1, 1:-1]
    return 1e6 * float((iso & z).sum()) / max(int(z.sum()), 1)


def pairs_job(job):
    d, variants, out, _ = job
    name = os.path.basename(d)[7:]
    rows = set_rows(d)
    res = []
    rel = f"{TMP}/{os.getpid()}-{name}"
    tmp = os.path.join(replay.REPO, rel)
    near = zones()[0]["near"]
    try:
        for p in range(len(rows) - 1):
            ra, rb = rows[p], rows[p + 1]
            if ra[2]["size"] != rb[2]["size"]:
                continue
            w, h = map(int, ra[2]["size"].split("x"))
            hdr = int(ra[2]["hdr"])
            sa, sb = load_slot(d, ra), load_slot(d, rb)
            write_inputs(tmp, w, h, int(ra[2]["frame"]), hdr, sa, sb)
            real = replay.to_rgb(sb[2], hdr)
            x, y = unpack(sb[0])
            sp = np.hypot(x, y) * W4 / w
            iy, ix = (np.arange(H4) * h // H4).clip(0, h - 1), (np.arange(W4) * w // W4).clip(0, w - 1)
            moving = near & ((sp > 12) & (sp < 5000))[iy][:, ix]
            row = {"set": name, "pair": p + 1, "px_per_frame": round(speed(sb[0], w, h)), "isolated_real": isolated(real, near)}
            gens = [generate(rel, spv, flags, 0.5, hdr) for _, spv, flags in variants]
            first = gens[0].astype(np.int16)
            for (vn, _, _), g in zip(variants, gens):
                gi = g.astype(np.int16)
                row[f"isolated_{vn}"] = isolated(g, near)
                row[f"held_{vn}"] = 100.0 * float(((np.abs(gi - real.astype(np.int16)).max(-1) <= 1) & moving).sum()) / max(int(moving.sum()), 1)
                row[f"diff_{vn}"] = 100.0 * float(((np.abs(gi - first).max(-1) > 24) & near).sum()) / int(near.sum())
            sheet(os.path.join(out, f"{name}-p{p + 1}.jpg"), gens + [real])
            res.append(row)
        return res
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


# ---------------------------------------------------------------- command line
def parse_variant(arg):
    name, _, rest = arg.partition("=")
    comp, _, flags = rest.rpartition(":")
    if len(comp) < 2 or not flags or any(c not in "0123456789abcdefABCDEF" for c in flags):
        comp, flags = rest, "0"  # no flags (a drive letter's colon is not one)
    if not name or not comp:
        sys.exit(f"variant '{arg}': <name>=<mvfg.comp | tree>[:<flags hex>]")
    ns = argparse.Namespace(comp=None if comp == "tree" else comp)
    replay.cmd_build(ns)
    return name, replay.mvfg_spv(ns)[0], flags


def mean(rows, key):
    return sum(r[key] for r in rows) / len(rows)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("cmd", choices=("truth", "pairs"))
    ap.add_argument("out", help="folder for scores.csv and the sheets")
    ap.add_argument("variants", nargs="+", help="<name>=<mvfg.comp | tree>[:<hud_mask bits, hex>]")
    ap.add_argument("--doubled", action="store_true", help="truth: F2's vectors doubled and t = 0.5, not composed and measured")
    ap.add_argument("--jobs", type=int, default=3, help="sets replayed at a time (each on one lavapipe thread)")
    argv = sys.argv[1:]
    names = argv[argv.index("--") + 1:] if "--" in argv else []
    a = ap.parse_args(argv[:argv.index("--")] if "--" in argv else argv)
    os.makedirs(a.out, exist_ok=True)
    variants = [parse_variant(v) for v in a.variants]
    vn = [v[0] for v in variants]
    sets = find_sets(names, 3 if a.cmd == "truth" else 2)
    if not sets:
        sys.exit("no set to score (truth needs three consecutive frames, pairs two)")
    jobs = [(d, variants, a.out, a.doubled) for d in sets]
    rows = []
    with cf.ProcessPoolExecutor(a.jobs) as ex:
        if a.cmd == "truth":
            for row in ex.map(truth_job, jobs):
                if "skipped" in row:
                    print(f"{row['set']}: skipped, {row['skipped']}", flush=True)
                    continue
                rows.append(row)
                print(f"{row['set'][:34]:34s} {row['px_per_frame']:4d} px  t {row['t']:.2f} | nearest {row['err8_near_nearest']:5.2f} "
                      f"blend {row['err8_near_blend']:5.2f} | " + " | ".join(
                          f"{v} err8 {row[f'err8_near_{v}']:5.2f} gross {row[f'gross_near_{v}']:5.2f} %" for v in vn), flush=True)
        else:
            for res in ex.map(pairs_job, jobs):
                for row in res:
                    rows.append(row)
                    print(f"{row['set'][:28]:28s} p{row['pair']} {row['px_per_frame']:4d} px  real {row['isolated_real']:5.0f} | " + " | ".join(
                        f"{v} isolated {row[f'isolated_{v}']:5.0f} held {row[f'held_{v}']:5.1f} % diff {row[f'diff_{v}']:5.2f} %"
                        for v in vn), flush=True)
    if not rows:
        sys.exit("nothing scored")
    with open(os.path.join(a.out, "scores.csv"), "w", newline="") as f:
        wr = csv.DictWriter(f, fieldnames=list(rows[0]))
        wr.writeheader()
        wr.writerows(rows)
    if a.cmd == "truth":
        print(f"mean of {len(rows)} sets | nearest real frame: err8 near {mean(rows, 'err8_near_nearest'):.3f} all {mean(rows, 'err8_all_nearest'):.3f}"
              f" | blend: near {mean(rows, 'err8_near_blend'):.3f} all {mean(rows, 'err8_all_blend'):.3f}")
        for v in vn:
            print(f"  {v}: err8 near {mean(rows, f'err8_near_{v}'):.3f} all {mean(rows, f'err8_all_{v}'):.3f} | gross near "
                  f"{mean(rows, f'gross_near_{v}'):.2f} % | err1 near {mean(rows, f'err1_near_{v}'):.3f} all {mean(rows, f'err1_all_{v}'):.3f}"
                  f" | dark near {mean(rows, f'dark_near_{v}'):.3f} % all {mean(rows, f'dark_all_{v}'):.3f} %")
    else:
        print(f"mean of {len(rows)} pairs | real frame: isolated {mean(rows, 'isolated_real'):.0f}")
        for v in vn:
            print(f"  {v}: isolated {mean(rows, f'isolated_{v}'):.0f} | held {mean(rows, f'held_{v}'):.1f} % | diff {mean(rows, f'diff_{v}'):.2f} %")
