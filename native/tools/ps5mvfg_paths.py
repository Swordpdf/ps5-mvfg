"""ps5mvfg_paths.py - the one folder this project owns on the console.

Settings flags and runtime state live in /data/ps5-mvfg, every log/dump/capture in
/data/ps5-mvfg/logs, the Lossless.dll folder and player patches below the root.
"""

DATA = "/data/ps5-mvfg"
LOGS = DATA + "/logs"
LSFG = DATA + "/ps5-lsfg"
PATCHES = DATA + "/ps5-fg-patches"


def data(name):
    return DATA + "/" + name


def log(name):
    return LOGS + "/" + name


def asset(name):
    return LSFG + "/" + name


def ensure_dirs(ftp):
    """Create the folder tree over FTP (MKD is not an error when it already exists)."""
    for path in (DATA, LOGS, LSFG, PATCHES):
        try:
            ftp.mkd(path)
        except Exception:
            pass


def list_entries(ftp, path):
    """The raw LIST lines of an FTP directory (empty when it does not exist)."""
    lines = []
    try:
        ftp.retrlines("LIST " + path, lines.append)
    except Exception:
        return []
    return [line for line in lines if line.strip()]


def list_names(ftp, path):
    """The entry names in an FTP directory (empty when it does not exist)."""
    return [line.split()[-1] for line in list_entries(ftp, path)]