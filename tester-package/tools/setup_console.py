"""One-time console setup for the ps5-fg tester builds, over the console's FTP server:
  - copies YOUR Lossless.dll (Lossless Scaling 3.2.2.0, from your Steam copy) to
    /data/ps5-mvfg/ps5-lsfg/Lossless.dll (checked here first: other versions are refused - the payload checks it
    again),
  - sets the settings the 40->120 build expects (folders in /data/ps5-mvfg): ps5-fg-mvfg (its own motion-vector
    frame generation; without it the 120 build runs Lossless Scaling), ps5-fg-nosuspend (a driver speed switch),
    ps5-fg-flow75 (Lossless Scaling's quality setting). The 30->60 build ignores them.

usage: python setup_console.py <console-ip> <path to Lossless.dll> [--port 2121]
       python setup_console.py <console-ip> --flags list | set NAME | clear NAME
       python setup_console.py <console-ip> --uninstall     (removes /data/ps5-mvfg: the DLL, settings and logs)
"""
import ftplib, io, sys
import ps5mvfg_paths

DLL_SIZE, DLL_FNV = 7521280, 0xF472BFAC9B8E3813
FLAGS = ["mvfg", "nosuspend", "flow75"]

args = [x for x in sys.argv[1:]]
port = 2121
if "--port" in args:
    i = args.index("--port"); port = int(args[i + 1]); del args[i:i + 2]
if len(args) < 2:
    sys.exit(__doc__)
host = args[0]

def fnv(d):
    h = 0xCBF29CE484222325
    for b in d:
        h = ((h ^ b) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h

def connect():
    f = ftplib.FTP()
    f.connect(host, port, timeout=20)
    f.login()
    f.set_pasv(True)
    return f

def data_entries(f):
    return [(line[0], line.split()[-1]) for line in ps5mvfg_paths.list_entries(f, ps5mvfg_paths.DATA)]

if args[1] == "--flags":
    f = connect()
    present = sorted(n for t, n in data_entries(f) if t == "d" and n.startswith("ps5-fg-"))
    if len(args) < 3 or args[2] == "list":
        print("settings:", " ".join(p[len("ps5-fg-"):] for p in present) or "(none)")
    elif args[2] in ("set", "clear") and len(args) > 3:
        name = "ps5-fg-" + args[3]
        if args[2] == "set":
            print(name + ": already set" if name in present else f.sendcmd("MKD " + ps5mvfg_paths.data(name)))
        else:
            print(f.sendcmd("RMD " + ps5mvfg_paths.data(name)) if name in present else name + ": was not set")
    else:
        sys.exit(__doc__)
    f.quit()
    sys.exit(0)

if args[1] == "--uninstall":
    f = connect()
    for path in (ps5mvfg_paths.LOGS, ps5mvfg_paths.LSFG, ps5mvfg_paths.PATCHES):
        for line in ps5mvfg_paths.list_entries(f, path):
            name = line.split()[-1]
            child = path + "/" + name
            try:
                if line[0] == "d":
                    for sub in ps5mvfg_paths.list_entries(f, child):
                        if sub.strip() and sub[0] != "d":
                            f.delete(child + "/" + sub.split()[-1])
                    f.sendcmd("RMD " + child)
                else:
                    f.delete(child)
                print("removed", child)
            except ftplib.error_perm as e:
                print("could not remove", child, e)
        try:
            f.sendcmd("RMD " + path)
        except ftplib.error_perm:
            pass
    for t, n in data_entries(f):
        path = ps5mvfg_paths.data(n)
        try:
            if t == "d":
                f.sendcmd("RMD " + path)
            else:
                f.delete(path)
            print("removed", path)
        except ftplib.error_perm as e:
            print("could not remove", path, e)
    try:
        f.sendcmd("RMD " + ps5mvfg_paths.DATA)
    except ftplib.error_perm:
        pass
    f.quit()
    sys.exit(0)

dll = open(args[1], "rb").read()
if len(dll) != DLL_SIZE or fnv(dll) != DLL_FNV:
    sys.exit("This Lossless.dll (%d bytes, id %016x) is not Lossless Scaling 3.2.2.0's (%d bytes, id %016x). "
             "Only that version is supported." % (len(dll), fnv(dll), DLL_SIZE, DLL_FNV))
print("Lossless.dll: Lossless Scaling 3.2.2.0 - OK")
f = connect()
ps5mvfg_paths.ensure_dirs(f)
f.storbinary("STOR " + ps5mvfg_paths.asset("Lossless.dll"), io.BytesIO(dll))
print("copied to " + ps5mvfg_paths.asset("Lossless.dll"))
names = [n for t, n in data_entries(f)]
for fl in FLAGS:
    n = "ps5-fg-" + fl
    print(n + ": already set" if n in names else (f.sendcmd("MKD " + ps5mvfg_paths.data(n)), n + ": set")[1])
f.quit()
print("done - see README.md for how to start it")