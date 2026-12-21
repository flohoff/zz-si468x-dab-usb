#!/usr/bin/env python3
# SPDX-License-Identifier: CC0-1.0
"""Pack Si468x patch + firmware into the SPI flash image (see si468x_image.h)."""
import argparse
import struct
import sys
import zlib

MAGIC = 0x38363453  # "S468"
VERSION = 1
HEADER_OFF, PATCH_OFF, PATCH_MAX = 0x0, 0x1000, 0xF000
FW_OFF, FW_MAX = 0x10000, 0x80000
FMT = "<IHHIIIIII"  # header without header_crc32
HEADER_SIZE = struct.calcsize(FMT) + 4


def crc(data):
    return zlib.crc32(data) & 0xFFFFFFFF


def pack(patch, fw):
    if len(patch) > PATCH_MAX or len(fw) > FW_MAX:
        sys.exit("input too large")
    hdr = struct.pack(FMT, MAGIC, VERSION, HEADER_SIZE, PATCH_OFF, len(patch),
                      crc(patch), FW_OFF, len(fw), crc(fw))
    hdr += struct.pack("<I", crc(hdr))
    img = bytearray(b"\xff" * (FW_OFF + len(fw)))
    img[HEADER_OFF:HEADER_OFF + len(hdr)] = hdr
    img[PATCH_OFF:PATCH_OFF + len(patch)] = patch
    img[FW_OFF:FW_OFF + len(fw)] = fw
    return bytes(img)


def check(img):
    n = struct.calcsize(FMT)
    magic, ver, hsz, poff, plen, pcrc, foff, flen, fcrc = struct.unpack_from(FMT, img)
    (hcrc,) = struct.unpack_from("<I", img, n)
    errs = []
    if magic != MAGIC or ver != VERSION or hsz != HEADER_SIZE:
        errs.append("bad magic/version")
    if crc(img[:n]) != hcrc:
        errs.append("header crc")
    if crc(img[poff:poff + plen]) != pcrc:
        errs.append("patch crc")
    if crc(img[foff:foff + flen]) != fcrc:
        errs.append("fw crc")
    print(f"patch {plen} B @0x{poff:x} crc {pcrc:08x}, fw {flen} B @0x{foff:x} crc {fcrc:08x}")
    return errs


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--patch")
    ap.add_argument("--fw")
    ap.add_argument("-o", "--output")
    ap.add_argument("--check", help="verify an image or readback")
    a = ap.parse_args()
    if a.check:
        errs = check(open(a.check, "rb").read())
        print("FAIL: " + ", ".join(errs) if errs else "OK")
        sys.exit(bool(errs))
    if not (a.patch and a.fw and a.output):
        ap.error("need --patch, --fw, -o")
    img = pack(open(a.patch, "rb").read(), open(a.fw, "rb").read())
    open(a.output, "wb").write(img)
    print(f"{a.output}: {len(img)} B")
    errs = check(img)
    sys.exit(bool(errs))


main()
