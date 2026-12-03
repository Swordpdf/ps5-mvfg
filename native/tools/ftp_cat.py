"""Print a text file from the console's /data/ps5-mvfg over FTP (read-only), optionally only lines matching a regex or the last N.
usage: python -I ftp_cat.py ps5-worker.txt [--grep REGEX] [--tail N] [--host <console-ip>]
"""
import argparse
import ftplib
import io
import re
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # localcfg is next to this script (-I leaves it off sys.path)
import ps5mvfg_paths
import localcfg  # noqa: E402 - console address and local paths: env vars or native/tools/local.json (not in git)

ap = argparse.ArgumentParser()
ap.add_argument("name")
ap.add_argument("--grep")
ap.add_argument("--tail", type=int, default=0)
ap.add_argument("--host", default=None, help="the console's address (default: PS5_HOST or native/tools/local.json)")
a = ap.parse_args()
a.host = localcfg.require_host(a.host)
f = ftplib.FTP()
f.connect(a.host, 2121, timeout=30)
f.login()
f.set_pasv(True)
buf = io.BytesIO()
name = a.name.lstrip("/")
if name.startswith("ps5-mvfg/"):
    path = ps5mvfg_paths.DATA + "/" + name
elif name.startswith("ps5-"):
    path = ps5mvfg_paths.log(name)
else:
    path = ps5mvfg_paths.data(name)
f.retrbinary("RETR " + path, buf.write)
f.quit()
lines = buf.getvalue().decode("utf-8", "replace").splitlines()
if a.grep:
    lines = [l for l in lines if re.search(a.grep, l)]
if a.tail:
    lines = lines[-a.tail:]
print("\n".join(lines))
