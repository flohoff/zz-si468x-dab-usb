#!/usr/bin/env python3
"""Capture RTCM frames from the board (`r` command) and verify them."""
import argparse, collections, os, select, termios, time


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

    drain(0.5)
    os.write(fd, b"r")
    data.clear()
    drain(secs)
    os.write(fd, b"q")
    drain(2)
    os.close(fd)
    return bytes(data)


def parse(d):
    tail = d.rfind(b"\r\nrtcm:")
    body = d[:tail] if tail >= 0 else d
    i, ok, junk, types = 0, 0, 0, collections.Counter()
    while i < len(body):
        if body[i] == 0xD3 and i + 3 <= len(body):
            n = ((body[i + 1] & 3) << 8 | body[i + 2]) + 6
            f = body[i:i + n]
            if len(f) == n and crc24q(f) == 0:
                ok += 1
                types[f[3] << 4 | f[4] >> 4] += 1
                i += n
                continue
        junk += 1
        i += 1
    return ok, junk, types, d[tail:].decode("latin1").strip() if tail >= 0 else ""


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
    ok, junk, types, summary = parse(data)
    print(f"frames {ok}, non-frame bytes {junk}, types {dict(types)}")
    print(summary)
    raise SystemExit(0 if ok and not junk else 1)
