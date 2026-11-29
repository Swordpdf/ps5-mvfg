"""scrub.py - tester builds must not carry the builder's user name (it is in the driver's and VMA's assert paths,
/home/<user>/...). Same-length replacement, so nothing moves.
  python3 scrub.py <in> <out> <user>   copy <in> to <out> with /home/<user>/ -> /home/xxxx/
  python3 scrub.py --check <file> <user>  exit 1 if <user> is anywhere in <file> (any case), printing each place.
    A user name that is also an ordinary word (e.g. "steam", which the payload's own text uses) can be allowed in
    known phrases: SCRUB_ALLOW="phrase,phrase" (any case); a hit inside one of them is not counted."""
import os
import sys

if sys.argv[1] == "--check":
    data, user = open(sys.argv[2], "rb").read().lower(), sys.argv[3].lower()
    allow = [p.strip().lower() for p in os.environ.get("SCRUB_ALLOW", "").split(",") if p.strip()]
    n = 0
    for enc in ("ascii", "utf-16-le"):
        needle = user.encode(enc)
        phrases = [p.encode(enc) for p in allow]
        i = data.find(needle)
        while i >= 0:
            allowed = False
            for p in phrases:
                j = p.find(needle)
                while j >= 0 and not allowed:
                    allowed = data[i - j:i - j + len(p)] == p
                    j = p.find(needle, j + 1)
            ctx = data[max(0, i - 40):i + len(needle) + 40].decode("latin-1")
            print("  %s %s at %#x: ...%s..." % ("allowed" if allowed else "FOUND", enc, i,
                                                "".join(c if " " <= c <= "~" else "." for c in ctx)))
            n += 0 if allowed else 1
            i = data.find(needle, i + 1)
    print("scrub check: %s %s" % (sys.argv[2].rsplit("/", 1)[-1], "clean" if n == 0 else "STILL HAS THE USER NAME x%d" % n))
    sys.exit(1 if n else 0)
src, dst, user = sys.argv[1], sys.argv[2], sys.argv[3].encode()
data = open(src, "rb").read()
old, new = b"/home/" + user + b"/", b"/home/" + b"x" * len(user) + b"/"
print("scrub: %d paths in %s" % (data.count(old), src.rsplit("/", 1)[-1]))
open(dst, "wb").write(data.replace(old, new))
