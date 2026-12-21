#!/usr/bin/env python3
# SPDX-License-Identifier: CC0-1.0
"""Capture the board's raw RTCM output and verify the frames."""
import argparse, collections, os, re, select, termios, time

NMEA = re.compile(rb"\$([ -~]*?)\*([0-9A-F]{2})\r\n")


def crc24q(d):
    c = 0
    for b in d:
        c ^= b << 16
        for _ in range(8):
            c <<= 1
            if c & 0x1000000:
                c ^= 0x1864CFB
    return c & 0xFFFFFF


def capture(dev, secs):
    fd = os.open(dev, os.O_RDWR | os.O_NOCTTY)
    a = termios.tcgetattr(fd)
    a[0] = a[1] = a[3] = 0  # raw: no echo, or the banner comes back as commands
    a[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
    termios.tcsetattr(fd, termios.TCSANOW, a)
    data = bytearray()

    def drain(t):
        end = time.time() + t
        while time.time() < end:
            if select.select([fd], [], [], 0.2)[0]:
                data.extend(os.read(fd, 4096))

    drain(secs)
    os.close(fd)
    return bytes(data)


def nmea_ok(m):
    cs = 0
    for c in m.group(1):
        cs ^= c
    return cs == int(m.group(2), 16)


def parse(d):
    i, ok, junk, types, nmea, bad, last = 0, 0, 0, collections.Counter(), 0, 0, b""
    while i < len(d):
        if d[i] == 0xD3 and i + 3 <= len(d):
            n = ((d[i + 1] & 3) << 8 | d[i + 2]) + 6
            f = d[i:i + n]
            if len(f) == n and crc24q(f) == 0:
                ok += 1
                types[f[3] << 4 | f[4] >> 4] += 1
                i += n
                continue
        m = NMEA.match(d, i) if d[i] == 0x24 else None
        if m:
            if nmea_ok(m):
                nmea += 1
                last = m.group(0).strip()
            else:
                bad += 1
            i = m.end()
            continue
        junk += 1
        i += 1
    return ok, junk, types, nmea, bad, last


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("-d", "--dev", default="/dev/ttyACM0")
    p.add_argument("-t", "--secs", type=float, default=30)
    p.add_argument("-o", "--out", help="save the raw capture")
    p.add_argument("--check", help="verify a saved capture instead")
    a = p.parse_args()
    data = open(a.check, "rb").read() if a.check else capture(a.dev, a.secs)
    if a.out and not a.check:
        open(a.out, "wb").write(data)
    ok, junk, types, nmea, bad, last = parse(data)
    print(f"frames {ok}, stray bytes {junk}, types {dict(types)}")
    print(f"nmea {nmea} ok, {bad} bad checksum; last: {last.decode()}")
    raise SystemExit(0 if ok and not junk and not bad else 1)
