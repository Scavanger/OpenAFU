#!/usr/bin/env python3
"""Small BMP helpers with no dependencies: read 8/24/32-bit BMPs, write PNG, compare two pictures.

  bmp.py png IN.bmp [OUT.png]          convert (for viewing)
  bmp.py diff A.bmp B.bmp [OUT.png]    count differing pixels; OUT shows them in red over a dimmed A
  bmp.py sheet OUT.png IN.bmp...       pictures at half size, two to a row (to look at several at once)
"""
import struct
import sys
import zlib


def read_ppm(b):
    parts, pos = [], 0
    while len(parts) < 4:  # P6 width height maxval (comments skipped)
        while b[pos:pos + 1].isspace():
            pos += 1
        if b[pos:pos + 1] == b"#":
            pos = b.index(b"\n", pos) + 1
            continue
        end = pos
        while not b[end:end + 1].isspace():
            end += 1
        parts.append(b[pos:end])
        pos = end
    pos += 1
    w, h = int(parts[1]), int(parts[2])
    rows = [[(b[pos + 3 * (y * w + x)], b[pos + 3 * (y * w + x) + 1], b[pos + 3 * (y * w + x) + 2]) for x in range(w)] for y in range(h)]
    return w, h, rows


def read_png(b):  # 8-bit RGB / RGBA, as write_png and the emulator write them
    i, idat, w, h, ct = 8, b"", 0, 0, 2
    while i < len(b):
        n = struct.unpack(">I", b[i:i + 4])[0]
        t, c = b[i + 4:i + 8], b[i + 8:i + 8 + n]
        if t == b"IHDR":
            w, h = struct.unpack(">II", c[:8])
            ct = c[9]
        elif t == b"IDAT":
            idat += c
        i += 12 + n
    raw, bpp = zlib.decompress(idat), (4 if ct == 6 else 3)
    stride, prev, rows = w * bpp, bytearray(w * bpp), []
    for y in range(h):
        f = raw[y * (stride + 1)]
        line = bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for x in range(stride):
            a = line[x - bpp] if x >= bpp else 0
            up = prev[x]
            ul = prev[x - bpp] if x >= bpp else 0
            if f == 1:
                line[x] = (line[x] + a) & 255
            elif f == 2:
                line[x] = (line[x] + up) & 255
            elif f == 3:
                line[x] = (line[x] + (a + up) // 2) & 255
            elif f == 4:
                pp = a + up - ul
                pa, pb, pc = abs(pp - a), abs(pp - up), abs(pp - ul)
                line[x] = (line[x] + (a if pa <= pb and pa <= pc else up if pb <= pc else ul)) & 255
        rows.append([tuple(line[bpp * x:bpp * x + 3]) for x in range(w)])
        prev = line
    return w, h, rows


def read(path):
    b = open(path, "rb").read()
    if b[:2] == b"P6":
        return read_ppm(b)
    if b[:4] == b"\x89PNG":
        return read_png(b)
    off = struct.unpack_from("<I", b, 10)[0]
    w, h = struct.unpack_from("<ii", b, 18)
    bpp = struct.unpack_from("<H", b, 28)[0]
    hdr = struct.unpack_from("<I", b, 14)[0]
    flip = h > 0
    h = abs(h)
    pal = []
    if bpp == 8:
        ncol = struct.unpack_from("<I", b, 46)[0] or 256
        p = 14 + hdr
        pal = [(b[p + 4 * i + 2], b[p + 4 * i + 1], b[p + 4 * i]) for i in range(ncol)]
    stride = ((w * bpp + 31) // 32) * 4
    rows = []
    for y in range(h):
        sy = h - 1 - y if flip else y
        r = b[off + sy * stride: off + sy * stride + stride]
        if bpp == 8:
            rows.append([pal[r[x]] for x in range(w)])
        else:
            n = bpp // 8
            rows.append([(r[x * n + 2], r[x * n + 1], r[x * n]) for x in range(w)])
    return w, h, rows


def write_png(path, w, h, rows):
    raw = b"".join(b"\0" + bytes(c for px in row for c in px) for row in rows)

    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xffffffff)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b"")
    open(path, "wb").write(png)


def diff(a, b, out=None):
    wa, ha, ra = read(a)
    wb, hb, rb = read(b)
    if (wa, ha) != (wb, hb):
        return -1
    n = 0
    vis = []
    for y in range(ha):
        row = []
        for x in range(wa):
            if ra[y][x] != rb[y][x]:
                n += 1
                row.append((255, 0, 0))
            else:
                p = ra[y][x]
                row.append((p[0] // 3, p[1] // 3, p[2] // 3))
        vis.append(row)
    if out:
        write_png(out, wa, ha, vis)
    return n


def sheet(out, paths, cols=2):
    imgs = [read(p) for p in paths]
    w, h = 320, 240
    rows_n = (len(imgs) + cols - 1) // cols
    canvas = [[(40, 40, 40)] * (w * cols) for _ in range(h * rows_n)]
    for i, (iw, ih, rows) in enumerate(imgs):
        ox, oy = (i % cols) * w, (i // cols) * h
        for y in range(min(h, ih // 2)):
            src = rows[2 * y]
            line = canvas[oy + y]
            for x in range(min(w, iw // 2)):
                line[ox + x] = src[2 * x]
    write_png(out, w * cols, h * rows_n, canvas)


if __name__ == "__main__":
    if sys.argv[1] == "png":
        w, h, rows = read(sys.argv[2])
        write_png(sys.argv[3] if len(sys.argv) > 3 else sys.argv[2].rsplit(".", 1)[0] + ".png", w, h, rows)
    elif sys.argv[1] == "diff":
        print(diff(sys.argv[2], sys.argv[3], sys.argv[4] if len(sys.argv) > 4 else None))
    elif sys.argv[1] == "sheet":
        sheet(sys.argv[2], sys.argv[3:])
