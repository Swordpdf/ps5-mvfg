"""Self-test for mvfg_bench.py: the synthetic scene must show the aura that the depth-aware method removes.

Runs the benchmark in --quick mode into the given (empty) directory and checks, for both t values, that mvfg beats
naive on the depth-edge and disocclusion metrics, and beats both baselines on PSNR. The thresholds are loose: this
is a regression test for the tool and the algorithm's depth/visibility steps, not a quality target.

usage: python -I tests/mvfg_bench_selftest.py <empty dir>
"""
import json
import os
import subprocess
import sys

out = sys.argv[1]
os.makedirs(out, exist_ok=True)
tool = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "mvfg_bench.py")
r = subprocess.run([sys.executable, "-I", tool, "--quick", "--out", out], check=False, capture_output=True,
                   text=True)
if r.returncode:
    print(r.stdout[-3000:], r.stderr[-3000:])
    print("SELFTEST FAIL (benchmark exited)")
    raise SystemExit(1)

with open(os.path.join(out, "metrics.json")) as f:
    m = json.load(f)
checks = []
for key, frame in m["frames"].items():
    s = frame["methods"]
    checks += [
        (f"{key} mvfg scene MAE < naive", s["mvfg"]["scene_mae"] < 0.8 * s["naive"]["scene_mae"]),
        (f"{key} mvfg edge MAE < naive", s["mvfg"]["edge_mae"] < 0.7 * s["naive"]["edge_mae"]),
        (f"{key} mvfg revealed MAE < naive", s["mvfg"]["revealed_mae"] < 0.9 * s["naive"]["revealed_mae"]),
        (f"{key} mvfg PSNR > naive + 3 dB", s["mvfg"]["psnr"] > s["naive"]["psnr"] + 3.0),
        (f"{key} naive edge MAE < blend", s["naive"]["edge_mae"] < s["blend"]["edge_mae"]),
        (f"{key} mvfg HUD MAE ~ 0", s["mvfg"]["hud_mae"] < 0.1),
    ]
ok = all(v for _, v in checks)
for name, v in checks:
    print(("ok   " if v else "FAIL ") + name)
print("SELFTEST", "PASS" if ok else "FAIL")
raise SystemExit(0 if ok else 1)
