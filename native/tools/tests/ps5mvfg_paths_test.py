#!/usr/bin/env python3
"""Host check of the console path layout: the C header and the PC tools agree, every source uses the new
folder, and the shipped driver archives hold no old path in an allocated section.

    python3 native/tools/tests/ps5mvfg_paths_test.py
"""
import os
import re
import subprocess
import sys

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
sys.path.insert(0, os.path.join(REPO, "native", "tools"))
import ps5mvfg_paths  # noqa: E402

fails = []


def check(cond, what):
    if not cond:
        fails.append(what)
        print("FAIL", what)


check(ps5mvfg_paths.DATA == "/data/ps5-mvfg", "DATA")
check(ps5mvfg_paths.LOGS == "/data/ps5-mvfg/logs", "LOGS")
check(ps5mvfg_paths.LSFG == "/data/ps5-mvfg/ps5-lsfg", "LSFG")
check(ps5mvfg_paths.PATCHES == "/data/ps5-mvfg/ps5-fg-patches", "PATCHES")
check(ps5mvfg_paths.data("ps5-fg-stats") == "/data/ps5-mvfg/ps5-fg-stats", "data()")
check(ps5mvfg_paths.log("ps5-worker.txt") == "/data/ps5-mvfg/logs/ps5-worker.txt", "log()")
check(ps5mvfg_paths.asset("Lossless.dll") == "/data/ps5-mvfg/ps5-lsfg/Lossless.dll", "asset()")

header = open(os.path.join(REPO, "native", "ps5mvfg_paths.h"), encoding="utf-8").read()
for macro in ("PS5MVFG_DIR", "PS5MVFG_LOG_DIR", "PS5MVFG_LSFG_DIR", "PS5MVFG_PATCH_DIR",
              "PS5MVFG_FILE", "PS5MVFG_LOG", "PS5MVFG_ASSET"):
    check(re.search(r"#define\s+%s\b" % macro, header) is not None, "header " + macro)

# the profile and cleanup code build their paths from a root macro: it must be the console folder, not /data
for name, macro in (("profiles.inc", "FG_PROFILE_ROOT"), ("cleanup.inc", "FG_CLEANUP_ROOT")):
    text = open(os.path.join(REPO, "native", "one", name), encoding="utf-8").read()
    check(re.search(r'#define\s+%s\s+"/data/ps5-mvfg"' % macro, text) is not None,
          "%s: %s must default to /data/ps5-mvfg" % (name, macro))

# every file under /data/ps5-mvfg is either one of its folders or keeps the ps5- prefix (catches /lsfg, /pssroff-gpumem)
subdirs = ("logs", "ps5-lsfg", "ps5-fg-patches", "ps5-fg-presets")

# no source may still name an old root-level file (comments included: the docs use the same layout)
exts = (".c", ".h", ".inc", ".cpp", ".py", ".sh")
self_path = os.path.abspath(__file__)
skip_dirs = {".git", "docs", "third_party", "__pycache__"}
allowed = ("/data/user/patches/",)
for root, dirs, files in os.walk(REPO):
    dirs[:] = [d for d in dirs if d not in skip_dirs]
    for name in files:
        if not name.endswith(exts):
            continue
        path = os.path.join(root, name)
        if os.path.abspath(path) == self_path or name == "patch_prebuilt_paths.py":
            continue  # they name the old paths by definition
        try:
            text = open(path, encoding="utf-8", errors="replace").read()
        except OSError:
            continue
        for m in re.finditer(r"/data/ps5-(?!mvfg)[A-Za-z0-9_.*?<>%/-]*", text):
            if m.group(0) == "/data/ps5-":
                continue  # lsfg_test's redirect prefix, not a file
            if not m.group(0).startswith(allowed):
                check(False, "%s: %s" % (os.path.relpath(path, REPO), m.group(0)))
                break
        for m in re.finditer(r"/data/ps5-mvfg/([A-Za-z0-9_.*?<>%/-]+)", text):
            seg = m.group(1).split("/")[0].rstrip(".")
            if seg.startswith("ps5-") or seg in subdirs:
                continue
            check(False, "%s: %s has no ps5- prefix" % (os.path.relpath(path, REPO), m.group(0)))
            break

# the archives the module links must not keep a run-time old path
r = subprocess.run([sys.executable, os.path.join(REPO, "native", "tools", "patch_prebuilt_paths.py"), "--check"],
                   capture_output=True, text=True)
check(r.returncode == 0, "prebuilt archives still hold an old path:\n" + r.stdout + r.stderr)

print("PASS" if not fails else "%d failure(s)" % len(fails))
sys.exit(1 if fails else 0)