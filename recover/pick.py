#!/usr/bin/env python3
"""Choose a good copy from repeated reads of a file on decaying flash.

  pick.py reads.bin SIZE out.bin [--check wifi|gzip|none]

wifi  MediaTek "MTKW" WiFi RAM code: CRC32 at offset 4 covers everything from offset 8.
gzip  a gzip stream at offset 0.
none  no checksum known: take the most frequent copy, and refuse without a clear majority.

A copy that passes a checksum is proven good even if it was read only once: on a weak
block most reads are wrong, so the majority can be wrong too.
"""
import argparse, sys, zlib
from collections import Counter

def wifi(b): return b[:4] == b"MTKW" and zlib.crc32(b[8:]) == int.from_bytes(b[4:8], "little")
def gz(b):
    z = zlib.decompressobj(31)
    try: z.decompress(b)
    except zlib.error: return False
    return z.eof

a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
a.add_argument("reads"); a.add_argument("size", type=int); a.add_argument("out")
a.add_argument("--check", choices=["wifi", "gzip", "none"], default="none")
o = a.parse_args()
data = open(o.reads, "rb").read()
if o.size <= 0 or not data or len(data) % o.size: sys.exit(f"{len(data)} bytes is not a whole number of {o.size}-byte copies")
copies = Counter(data[i:i + o.size] for i in range(0, len(data), o.size))
total = sum(copies.values())
print(f"{total} reads, {len(copies)} different")
for off in range(0, o.size, 1024):
    v = Counter()
    for c, n in copies.items(): v[c[off:off + 1024]] += n
    if len(v) > 1: print(f"  weak block 0x{off:x}: {len(v)} variants, best agrees in {v.most_common(1)[0][1]}/{total}")
if o.check == "none":
    best, n = copies.most_common(1)[0]
    if n * 2 <= total: sys.exit("no copy has a majority; read more times or find a checksum")
    print(f"majority copy, {n}/{total}: likely good, not proven")
else:
    good = [c for c in copies if {"wifi": wifi, "gzip": gz}[o.check](c)]
    if not good: sys.exit("no copy passes the checksum; read more times")
    if len(good) > 1: sys.exit("several different copies pass the checksum, compare them by hand")
    best = good[0]; print(f"checksum passed in {copies[best]}/{total} reads")
open(o.out, "wb").write(best)
