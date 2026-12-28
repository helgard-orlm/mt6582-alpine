#!/usr/bin/env python3
"""Pack the stock MediaTek kernel and a tiny initramfs into a boot image.

  mkboot.py --stock boot_or_recovery.img --busybox busybox.static --init init --out boot_linux.img

The kernel, load addresses and page size are taken from the stock image. Images from devices
without the 512-byte MediaTek section header are refused. Built and booted with a 2048-byte page size.
"""
import argparse, gzip, struct, sys
MTK = b"\x88\x16\x88\x58"

def cpio(entries):
    out = b""
    for ino, (name, mode, data, rdev) in enumerate(entries + [("TRAILER!!!", 0, b"", (0, 0))], 1):
        n = name.encode() + b"\0"
        h = b"070701" + b"".join(b"%08x" % x for x in (ino, mode, 0, 0, 1, 0, len(data), 0, 0, *rdev, len(n), 0)) + n
        out += h + bytes(-len(h) % 4) + data + bytes(-len(data) % 4)
    return out + bytes(-len(out) % 512)

a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
for n in ("stock", "busybox", "init", "out"): a.add_argument("--" + n, required=True)
a.add_argument("--limit", type=lambda s: int(s, 0), default=0x1000000, help="size of the boot partition (default 16 MiB, check yours)")
o = a.parse_args()
rd = lambda p: open(p, "rb").read()
s = rd(o.stock)
if s[:8] != b"ANDROID!": sys.exit("not an Android boot image")
ksize, page = struct.unpack_from("<I", s, 8)[0], struct.unpack_from("<I", s, 36)[0]
kernel = s[page:page + ksize]
if page not in (2048, 4096) or kernel[:4] != MTK or kernel[8:14] != b"KERNEL": sys.exit("no MediaTek KERNEL section")
body = struct.unpack_from("<I", kernel, 4)[0]
if 512 + body > len(kernel): sys.exit("kernel is truncated")
kernel = kernel[:512 + body]

D, X, Z = 0o040755, 0o100755, (0, 0)
root = cpio([(d, D, b"", Z) for d in ("bin", "dev", "proc", "sys", "mnt", "sbin")] +
            [("dev/console", 0o020600, b"", (5, 1)), ("dev/null", 0o020666, b"", (1, 3)),
             ("bin/busybox", X, rd(o.busybox), Z), ("init", X, rd(o.init), Z)])
gz = gzip.compress(root, 9, mtime=0)
ramdisk = MTK + struct.pack("<I", len(gz)) + b"ROOTFS".ljust(32, b"\0") + b"\xff" * 472 + gz
head = bytearray(s[:page])
struct.pack_into("<I", head, 8, len(kernel)); struct.pack_into("<I", head, 16, len(ramdisk))
pad = lambda b: b + bytes(-len(b) % page)
img = bytes(head) + pad(kernel) + pad(ramdisk)
if len(img) > o.limit: sys.exit(f"image is {len(img)} bytes, partition holds {o.limit}")
open(o.out, "wb").write(img); print(f"{o.out}: {len(img)} bytes, ramdisk {len(gz)}")
