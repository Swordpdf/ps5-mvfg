"""Collect the ps5-fg logs from the console (FTP, read-only) into a zip next to this script, to send back with your
report. It takes the text logs in /data/ps5-mvfg/logs and lists the settings in /data/ps5-mvfg; nothing on the console
is changed.

usage: python collect_logs.py <console-ip> [--port 2121]
"""
import ftplib, io, os, sys, time, zipfile
import ps5mvfg_paths

if len(sys.argv) < 2:
    sys.exit(__doc__)
host = sys.argv[1]
port = int(sys.argv[sys.argv.index("--port") + 1]) if "--port" in sys.argv else 2121
f = ftplib.FTP()
f.connect(host, port, timeout=20)
f.login()
f.set_pasv(True)
flags = sorted(n[len("ps5-fg-"):] for line in ps5mvfg_paths.list_entries(f, ps5mvfg_paths.DATA)
               for t, n in [(line[0], line.split()[-1])] if t == "d" and n.startswith("ps5-fg-"))
logs = [line.split()[-1] for line in ps5mvfg_paths.list_entries(f, ps5mvfg_paths.LOGS)
        if line.strip() and line[0] != "d" and line.split()[-1].endswith(".txt")]
here = os.path.dirname(os.path.abspath(__file__))
zpath = os.path.join(here, "ps5-fg-logs-%s.zip" % time.strftime("%Y%m%d-%H%M%S"))
with zipfile.ZipFile(zpath, "w", zipfile.ZIP_DEFLATED) as z:
    z.writestr("settings.txt", "settings: " + (" ".join(flags) or "(none)") + "\n")
    for n in logs:
        b = io.BytesIO()
        try:
            f.retrbinary("RETR " + ps5mvfg_paths.log(n), b.write)
        except ftplib.all_errors as e:
            print("skipped", n, e)
            continue
        if b.tell() > 20 * 1024 * 1024:
            print("skipped", n, "(over 20 MB)")
            continue
        z.writestr(n, b.getvalue())
        print("got", n, b.tell(), "bytes")
    sent = os.path.join(here, "logs")
    if os.path.isdir(sent):
        for n in sorted(os.listdir(sent)):
            z.write(os.path.join(sent, n), "pc-" + n)
f.quit()
print("saved", zpath)