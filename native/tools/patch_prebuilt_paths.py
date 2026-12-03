#!/usr/bin/env python3
"""patch_prebuilt_paths.py - move the shipped driver archives' console paths into /data/ps5-mvfg/logs.

The vendored archives in driver/prebuilt/lib were built from a tree this repository does not include (the full
Mesa/PSBC build), so they still hold the old root-level literals. The driver sources now use
native/ps5mvfg_paths.h; this script rewrites the archives' own literals to match, so a payload linked against them
writes its logs in the new folder too.

It is a relocation-aware ELF object rewrite, not a text substitution: the new paths are longer, so each one is
appended to the object's .rodata.str1.1 and the references that pointed at the old literal (a dedicated .L.str
symbol's value, or a section-symbol relocation's addend) are moved to it. Everything else (code, data, debug info)
is left as it was. Run it from the repository root:

    python3 native/tools/patch_prebuilt_paths.py           verify + patch the archives (idempotent)
    python3 native/tools/patch_prebuilt_paths.py --check   exit 1 if an old path is still present

A rebuild of the driver from source does not need this: build it with this repository's driver/ and the header gives
the same paths. Links: the archives are GPL-3.0 (driver/) and third-party (Mesa); see BUILD.md.
"""
import argparse
import os
import struct
import subprocess
import sys
import tempfile

TARGETS = {
    b"/data/ps5-lsfg-dbg.txt": b"/data/ps5-mvfg/logs/ps5-lsfg-dbg.txt",
    b"/data/ps5-lsfg-agc.txt": b"/data/ps5-mvfg/logs/ps5-lsfg-agc.txt",
    b"/data/ps5-isa.txt": b"/data/ps5-mvfg/logs/ps5-isa.txt",
    b"/data/ps5-isa-all.txt": b"/data/ps5-mvfg/logs/ps5-isa-all.txt",
    b"/data/ps5-devmem.txt": b"/data/ps5-mvfg/logs/ps5-devmem.txt",
    b"/data/ps5-hang": b"/data/ps5-mvfg/logs/ps5-hang",
}
ARCHIVES = ["driver/prebuilt/lib/libps5vk.ps5.a", "driver/prebuilt/lib/libpsbc_driver.ps5.a"]

SHT_PROGBITS, SHT_SYMTAB, SHT_RELA, SHT_NOBITS = 1, 2, 4, 8
SHF_ALLOC = 0x2
R_X86_64_64, R_X86_64_PC32, R_X86_64_32, R_X86_64_32S, R_X86_64_PLT32 = 1, 2, 10, 11, 4

# how a relocation's addend relates to the referenced byte: PC-relative entries carry the -4 the instruction needs
PCREL = {R_X86_64_PC32, R_X86_64_PLT32}


def shstrtab(data):
    shoff = struct.unpack_from("<Q", data, 0x28)[0]
    shentsize = struct.unpack_from("<H", data, 0x3a)[0]
    shnum = struct.unpack_from("<H", data, 0x3c)[0]
    shstrndx = struct.unpack_from("<H", data, 0x3e)[0]
    sh = [list(struct.unpack_from("<IIQQQQIIQQ", data, shoff + i * shentsize)) for i in range(shnum)]
    sec = sh[shstrndx]
    names = data[sec[4]:sec[4] + sec[5]]
    return data, sh, names, shentsize


def cstr(table, off):
    end = table.find(b"\0", off)
    return table[off:end if end >= 0 else len(table)]


def patch_object(data, label):
    data = bytearray(data)
    data, sh, names, shentsize = shstrtab(data)

    def name(sec):
        return cstr(names, sec[0]).decode()

    ro = next((i for i, s in enumerate(sh) if name(s) == ".rodata.str1.1"), None)
    if ro is None:
        return data, 0
    old_bytes = data[sh[ro][4]:sh[ro][4] + sh[ro][5]]
    hits = {t: old_bytes.find(t) for t in TARGETS if old_bytes.find(t) >= 0}
    if not hits:
        return bytes(data), 0

    # 1. append the new literals to .rodata.str1.1 and move its file copy to the end of the file
    new_map = {}
    add = b""
    for old, off in hits.items():
        new_map[old] = sh[ro][5] + len(add)
        add += TARGETS[old] + b"\0"
    align = max(1, sh[ro][8])
    pad = (-len(data)) % align
    ro_off = len(data) + pad
    # the old literals stay in place (debug info may still name them) but are blanked, so no tool finds the old
    # path in the archive and nothing can fall back to it
    scrubbed = bytearray(old_bytes)
    for old, off in hits.items():
        scrubbed[off:off + len(old) + 1] = b"\0" * (len(old) + 1)
    data += b"\0" * pad + bytes(scrubbed) + add
    sh[ro][4] = ro_off
    sh[ro][5] = len(old_bytes) + len(add)

    def off_of(sym_value, addend, rtype):
        return sym_value + addend + (4 if rtype in PCREL else 0)

    # 2. move every reference that named an old literal
    moved = 0
    for sec in sh:
        if sec[1] != SHT_RELA:
            continue
        symtab = sh[sec[6]]
        symdata = data[symtab[4]:symtab[4] + symtab[5]]
        entsize = symtab[9] or 24
        for at in range(sec[4], sec[4] + sec[5], 24):
            r_off, r_info, r_addend = struct.unpack_from("<QQq", data, at)
            sym = r_info >> 32
            rtype = r_info & 0xffffffff
            st_name, st_info, st_other, st_shndx, st_value, st_size = struct.unpack_from(
                "<IBBHQQ", symdata, sym * entsize)
            if st_shndx != ro:
                continue
            cur = off_of(st_value, r_addend, rtype)
            for old, new in new_map.items():
                if cur != hits[old]:
                    continue
                # a dedicated .L.str symbol moves with its literal; a section symbol only needs the addend
                if st_name and st_value == hits[old]:
                    sym_pos = symtab[4] + sym * entsize
                    struct.pack_into("<QQ", data, sym_pos + 8, new, len(TARGETS[old]) + 1)
                else:
                    struct.pack_into("<q", data, at + 16, new - st_value - (4 if rtype in PCREL else 0))
                moved += 1
                break

    # 3. write the moved section headers back
    shoff = struct.unpack_from("<Q", data, 0x28)[0]
    for i, sec in enumerate(sh):
        struct.pack_into("<IIQQQQIIQQ", data, shoff + i * shentsize, *sec)
    print(f"  {label}: {len(hits)} path(s) -> /data/ps5-mvfg/logs, {moved} reference(s) moved")
    return bytes(data), moved


def archive_members(path):
    out = subprocess.run(["ar", "t", path], capture_output=True, text=True, check=True).stdout.split()
    return out


def patch_archive(path):
    members = archive_members(path)
    with tempfile.TemporaryDirectory() as tmp:
        subprocess.run(["ar", "x", os.path.abspath(path)], cwd=tmp, check=True)
        total = 0
        for m in members:
            p = os.path.join(tmp, m)
            if not os.path.isfile(p) or open(p, "rb").read(4) != b"\x7fELF":
                continue
            data = open(p, "rb").read()
            new, moved = patch_object(data, m)
            if moved:
                open(p, "wb").write(new)
                total += moved
        if not total:
            print(f"  {path}: already patched")
            return 0
        # replace in place, then ar's symbol table (ranlib) follows the members
        for m in members:
            subprocess.run(["ar", "r", os.path.abspath(path), m], cwd=tmp, check=True)
        if subprocess.run(["ar", "s", os.path.abspath(path)], capture_output=True).returncode != 0:
            subprocess.run(["ranlib", os.path.abspath(path)], check=True)
        print(f"  {path}: {total} reference(s) moved")
        return total


def old_paths_present():
    """Old literals still reachable at run time: only allocated sections count (debug info may keep the old text)."""
    bad = []
    for path in ARCHIVES:
        members = archive_members(path)
        with tempfile.TemporaryDirectory() as tmp:
            subprocess.run(["ar", "x", os.path.abspath(path)], cwd=tmp, check=True)
            for m in members:
                p = os.path.join(tmp, m)
                if not os.path.isfile(p) or open(p, "rb").read(4) != b"\x7fELF":
                    continue
                data, sh, names, _ = shstrtab(open(p, "rb").read())
                for sec in sh:
                    if not (sec[2] & SHF_ALLOC) or sec[1] == SHT_NOBITS:
                        continue
                    body = data[sec[4]:sec[4] + sec[5]]
                    for old in TARGETS:
                        if old + b"\0" in body:
                            bad.append((path, m, old.decode()))
    return bad


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--check", action="store_true", help="only report old paths, change nothing")
    a = ap.parse_args()
    if a.check:
        bad = old_paths_present()
        for path, member, old in bad:
            print(f"OLD {path}({member}): {old}")
        print("clean" if not bad else f"{len(bad)} old path(s)")
        return 1 if bad else 0
    total = 0
    for path in ARCHIVES:
        total += patch_archive(path)
    bad = old_paths_present()
    for path, member, old in bad:
        print(f"STILL OLD {path}({member}): {old}")
    if bad:
        return 1
    print(f"done: {total} reference(s)")
    return 0


if __name__ == "__main__":
    sys.exit(main())