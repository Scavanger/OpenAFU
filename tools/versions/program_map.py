#!/usr/bin/env python3
"""Map another release of STTNG.OVL onto 1.01a's layout for the native combat (src/game/space/program.cpp).

  program_map.py STTNG-1.01a.OVL OTHER.OVL NAME [FIRST-END ...] > src/game/space/program_map_NAME.inc

  The earlier English release (Early): ... Early 1585e8-1594e8
  The German CD release: ... German

Writes positions only (no game content): the regions of 1.01a with the shift to the same place in the
other release, the pointers those regions do not translate exactly, and the texts that moved by other
amounts. How: the two programs' 32-bit address fixups are paired (same code or data around them, with
every fixup masked), which gives exact pairs of addresses the code uses; byte runs that match give more.
Region borders between two shifts are put where the bytes agree best. Check the result with the combat
addresses (every 0x... constant in src/game/space that falls in the data object must keep its pair).
"""
import bisect
import collections
import struct
import sys


def load(path):
    """The LE program at its preferred addresses with fixups applied, as src/formats/le_image.cpp loads it:
    objects and {site: value} of the 32-bit offset fixups."""
    d = open(path, 'rb').read()
    u32 = lambda o: struct.unpack_from('<I', d, o)[0]
    u16 = lambda o: struct.unpack_from('<H', d, o)[0]
    le = mz = None
    i = d.find(b'LE')
    while i >= 0 and le is None:  # DOS/4G bound: the LE header whose MZ stub points at it
        for m in range(0, i):
            if d[m:m + 2] == b'MZ' and m + 0x40 <= len(d) and m + u32(m + 0x3c) == i:
                le, mz = i, m
                break
        i = d.find(b'LE', i + 1)
    page_size, pages, last_bytes = u32(le + 0x28), u32(le + 0x14), u32(le + 0x2c)
    obj_table, obj_count = u32(le + 0x40), u32(le + 0x44)
    fix_pages, fix_recs = u32(le + 0x68), u32(le + 0x6c)
    data_pages = mz + u32(le + 0x80)
    objs = []
    for k in range(obj_count):
        o = le + obj_table + 24 * k
        size, base, flags, first, count = u32(o), u32(o + 4), u32(o + 8), u32(o + 12), u32(o + 16)
        b = bytearray(max(size, count * page_size))
        for j in range(count):
            p = first + j
            n = last_bytes if p == pages else page_size
            src = data_pages + (p - 1) * page_size
            b[j * page_size:j * page_size + n] = d[src:src + n]
        objs.append(dict(size=size, base=base, code=bool(flags & 4), first=first, count=count, b=b))
    fx = {}
    for ob in objs:
        for j in range(ob['count']):
            p = ob['first'] + j
            o = le + fix_recs + u32(le + fix_pages + 4 * (p - 1))
            end = le + fix_recs + u32(le + fix_pages + 4 * p)
            while o < end:
                src, flags = d[o], d[o + 1]
                o += 2
                off = struct.unpack_from('<h', d, o)[0]
                o += 2
                if flags & 0x40:
                    tobj = u16(o); o += 2
                else:
                    tobj = d[o]; o += 1
                typ = src & 0x0f
                if typ == 2:
                    continue
                if flags & 0x10:
                    toff = u32(o); o += 4
                else:
                    toff = u16(o); o += 2
                value = objs[tobj - 1]['base'] + toff
                pos = j * page_size + off
                if pos < 0 or pos >= ob['size'] or typ != 7:
                    continue
                struct.pack_into('<I', ob['b'], pos, value)
                fx[ob['base'] + pos] = value
    for ob in objs:
        del ob['b'][ob['size']:]
    return objs, fx


def masked(objs, fx):
    out = []
    for ob in objs:
        m = bytearray(ob['b'])
        for s in fx:
            if ob['base'] <= s < ob['base'] + ob['size']:
                k = s - ob['base']
                m[k:k + 4] = b'\xfe\xfe\xfe\xfe'
        out.append(bytes(m))
    return out


W = 32


def anchors(a, b):
    idx = {}
    for j in range(0, len(b) - W):
        k = b[j:j + W]
        idx[k] = -1 if k in idx else j
    out = {}
    for i in range(0, len(a) - W, 4):
        k = a[i:i + W]
        if k.count(0) > W // 2:
            continue
        j = idx.get(k)
        if j is not None and j >= 0:
            out[i] = j - i
    return out


def main():
    A, Afx = load(sys.argv[1])
    B, Bfx = load(sys.argv[2])
    name = sys.argv[3]
    Am, Bm = masked(A, Afx), masked(B, Bfx)
    base = [ob['base'] for ob in A]
    content = [anchors(Am[i], Bm[i]) for i in range(2)]
    # fixup pairs -> target pairs
    tm = collections.defaultdict(collections.Counter)
    for oi in range(2):
        pos = sorted(content[oi])
        for s in sorted(Afx):
            if not (base[oi] <= s < base[oi] + A[oi]['size']):
                continue
            k = s - base[oi]
            n = bisect.bisect_right(pos, k)
            for c in ([pos[n - 1]] if n > 0 else []) + ([pos[n]] if n < len(pos) else []):
                d = content[oi][c]
                if s + d in Bfx:
                    tm[Afx[s]][Bfx[s + d]] += 1
                    break
    tm = {t: c.most_common(1)[0][0] for t, c in tm.items()}
    regions = []
    bsize = [B[0]['size'], B[1]['size']]
    for oi in range(2):
        a, b, ba = Am[oi], Bm[oi], base[oi]
        pts = dict(content[oi])
        for ta, tb in tm.items():
            if ba <= ta < ba + len(a) and ba <= tb < ba + len(b):
                pts.setdefault(ta - ba, tb - ta)
        ps = sorted(pts)
        clean = []
        for n, p in enumerate(ps):
            if 0 < n < len(ps) - 1 and pts[ps[n - 1]] == pts[ps[n + 1]] != pts[p]:
                continue  # one address off its neighbours: a folded constant, not the layout
            clean.append((p, pts[p]))
        segs = []
        for p, d in clean:
            if segs and segs[-1][2] == d:
                segs[-1][1] = p
            else:
                segs.append([p, p, d])
        eq = lambda i, d: 0 <= i + d < len(b) and a[i] == b[i + d]
        start, final = 0, []
        for n, (s, e, d) in enumerate(segs):
            if n + 1 < len(segs):
                ns, _, nd = segs[n + 1]
                cur = best = 0
                bk = e + 1
                for k in range(e + 1, ns):
                    cur += eq(k, d) - eq(k, nd)
                    if cur > best:
                        best, bk = cur, k + 1
                final.append([start, bk, d])
                start = bk
            else:
                final.append([start, len(a), d])
        # merge away regions whose shift leaves the object (a few odd matches)
        merged = []
        for x, y, d in final:
            ok = abs(d) < 0x2000 and 0 <= x + d and y + d <= bsize[oi] + 0x2000
            if (not ok or (merged and merged[-1][2] == d)) and merged:
                merged[-1][1] = y
                continue
            merged.append([x, y, d])
        regions += [[ba + x, ba + y, d] for x, y, d in merged]
    # parts only 1.01a has (found by hand: where the shift drops a lot and the code names nothing in
    # between), given on the command line as FIRST-END: left zero
    for spec in sys.argv[4:]:
        first, end = (int(v, 16) for v in spec.split('-'))
        out = []
        for x, y, d in regions:
            if y <= first or x >= end:
                out.append([x, y, d])
                continue
            if x < first and first - x < 16 and out:  # a sliver: the region before reaches the cut
                out[-1][1] = first
            elif x < first:
                out.append([x, first, d])
            if not any(r[2] is None and r[0] == first for r in out):
                out.append([first, end, None])
            if y > end:
                nd = next((v - t for t, v in sorted(tm.items()) if t >= end), d)
                out.append([end, y, nd])
        regions = out

    def fwd(t):
        for x, y, d in regions:
            if x <= t < y:
                return None if d is None else t + d

    def inv(v):
        for x, y, d in regions:
            if d is not None and x + d <= v < y + d:
                return v - d

    def region_shift(t):
        for x, y, d in regions:
            if x <= t < y:
                return d

    # pairs far off their region's shift are chance matches (the same bytes elsewhere), not moves
    tm = {t: v for t, v in tm.items() if region_shift(t) is not None and abs(v - t - region_shift(t)) < 0x1000}
    # A code match can name a neighbouring slot of a translated text table.
    # Prefer the region when the two slots themselves point to paired strings.
    for t, v in tm.items():
        if t >= base[1] and t in Afx and v in Bfx and fwd(t) in Bfx and tm.get(Afx[t]) == Bfx[fwd(t)]:
            tm[t] = fwd(t)
    back = {v: k for k, v in tm.items()}
    ptrs = sorted({(v, back[v]) for v in Bfx.values() if v in back and inv(v) != back[v]})
    texts = []
    data_b = bytes(B[1]['b'])
    for ta, tb in sorted(tm.items()):
        if not (0xf0000 <= ta and 0xf0000 <= tb) or fwd(ta) == tb or ta >= 0x102c74:
            continue
        s = data_b[tb - 0xf0000:tb - 0xf0000 + 80]
        n = s.find(b'\0')
        if n > 0 and all(32 <= c < 127 or c in (9, 10, 13) for c in s[:n]):
            texts.append((ta, tb, n + 1))
    # The German combat strings are often longer than their English slots. Their
    # starts are paired by fixups even when the bytes between them cannot match.
    # Keep each complete string for Mem::literal, including adjacent short labels.
    literals = []
    if name == 'German':
        for first, last in [(0xf7e0c, 0xf7e0c), (0xf7e49, 0xf7e6f), (0xf7ea7, 0xf7ffa),
                            (0xf8545, 0xf8545), (0xf8e63, 0xf8e63), (0xfd4c5, 0xfd4ea),
                            (0xfd4f7, 0xfd517), (0xfd54b, 0xfd658), (0xfd686, 0xfd686),
                            (0xfd6b6, 0xfd6b6)]:
            ta = first
            while ta <= last:
                tb = tm.get(ta, fwd(ta))
                n = data_b.index(0, tb - base[1]) - (tb - base[1]) + 1
                literals.append((ta, tb, n))
                ta = base[1] + A[1]['b'].index(0, ta - base[1]) + 1
    p = print
    p('// SPDX-License-Identifier: GPL-3.0-or-later')
    p('// %s: STTNG.OVL of %d bytes (code 0x%x, data 0x%x bytes) laid out as 1.01a, the program the native combat'
      % (name, len(open(sys.argv[2], 'rb').read()), B[0]['size'], B[1]['size']))
    p('// was ported from. Positions only, no game content. Made by:')
    p('//   tools/versions/program_map.py STTNG-1.01a.OVL STTNG.OVL %s' % ' '.join(sys.argv[3:]))
    for spec in sys.argv[4:]:
        p('// %s: only 1.01a has it (left zero); no code names an address inside it.' % spec)
    p('// Regions of 1.01a: {first address, end, shift to the same place in that release, has one}.')
    p('const Region k%sRegions[] = {' % name)
    for x, y, d in regions:
        p('    {0x%x, 0x%x, %d, %s},' % (x, y, 0 if d is None else d, 'false' if d is None else 'true'))
    p('};')
    p('// Pointers of that release that the regions do not give back exactly: {value there, 1.01a value}.')
    p('const PointerPair k%sPointers[] = {' % name)
    row = ['{0x%x, 0x%x}' % pr for pr in ptrs]
    for i in range(0, len(row), 4):
        p('    ' + ', '.join(row[i:i + 4]) + ',')
    p('};')
    p('// Texts that moved by other amounts than their region: {1.01a address, address there, length}.')
    p('const TextMove k%sTexts[] = {' % name)
    row = ['{0x%x, 0x%x, %d}' % t for t in texts]
    for i in range(0, len(row), 3):
        p('    ' + ', '.join(row[i:i + 3]) + ',')
    p('};')
    if literals:
        p('// Complete localized literals: {1.01a address, address there, length including NUL}.')
        p('const TextMove k%sLiterals[] = {' % name)
        row = ['{0x%x, 0x%x, %d}' % t for t in literals]
        for i in range(0, len(row), 3):
            p('    ' + ', '.join(row[i:i + 3]) + ',')
        p('};')


if __name__ == '__main__':
    main()
