#!/usr/bin/env python3
"""Missing-callee report.

Our code cites the original routine it ports by address (0x24492, f24492, ...). The decompile lists
what every original routine calls. For each function of ours that cites an original routine A,
every routine A calls should show up in our port too (cited by address in that function, or ported
under a name we can recognise). A callee that is never cited is a candidate dropped side effect.

usage: callees.py SOURCE_ROOT calls.tsv [dirs...] > report.txt
calls.tsv: address<TAB>name<TAB>calls (from the decompile headers)
"""
import os, re, sys
from collections import defaultdict

root, calls_tsv = sys.argv[1], sys.argv[2]
dirs = sys.argv[3:] or ['src/game/away', 'src/game/script', 'src/game/sprite', 'src/platform/away_preview.cpp']

# routines that only log, check, allocate, format or redraw: their absence changes no game state
NOISE = set('''MonoPrint FatalError DebugStub_ReturnMinus1 sprintf strlen strcpy strcmp memset_like operator_new
operator_delete Free FreeChecked WindowMarkDirty_like MarkDirtyRows GfxSaveState GfxRestoreState GfxSetTarget
ListFind ListNth ListAppend ListRemove ListPushFront ListFreeAll DistanceSquared ResourceExists GetField38
BiosKeyboard SoundIsPlaying FUN_000b0b03 FUN_000b0874 FUN_000b595a FUN_000b2de9 FUN_00062b9c'''.split())

name_addr, callees, rname, module, writes_self = {}, {}, {}, {}, {}
for line in open(calls_tsv):
    p = line.rstrip('\n').split('\t')
    if len(p) < 2: continue
    a = int(p[0], 16); name_addr[p[1]] = a; rname[a] = p[1]
    callees[a] = [c for c in (p[2].split() if len(p) > 2 else [])]
    module[a] = p[3] if len(p) > 3 else ''
    writes_self[a] = int(p[5]) if len(p) > 5 and p[5].isdigit() else 1

# does a routine change anything (writes memory itself or through what it calls)? A routine that
# only reads (an accessor) cannot be a dropped side effect.
_changes = {}
def changes(a, depth=0):
    if a in _changes: return _changes[a]
    if depth > 12: return True
    _changes[a] = False  # (cycles)
    r = writes_self.get(a, 1) > 0
    if not r:
        for c in callees.get(a, []):
            if c in NOISE: continue
            ca = addr_of(c)
            if ca is not None and changes(ca, depth + 1): r = True; break
    _changes[a] = r
    return r

# how much a dropped call to a routine of this module is likely to change the game (2 high .. 0 low)
def weight(a):
    m = module.get(a, '')
    if re.search(r'newobj/|objects/|lib/sprite\.cpp|movement/|engineer/|main/sttng', m): return 2
    if re.search(r'sound|astro/|bridge/|space/', m): return 1
    return 0

def addr_of(n):
    if n in name_addr: return name_addr[n]
    m = re.match(r'FUN_([0-9a-f]{8})', n)
    return int(m.group(1), 16) if m else None

cite = re.compile(r'(?:0x|\bf)([0-9a-f]{5,6})\b')
def cited(text):
    out = set()
    for m in cite.finditer(text):
        v = int(m.group(1), 16)
        if 0x10000 <= v < 0xe0000: out.add(v)
    # routines we refer to by their verified name (e.g. SpriteDestroy, ObjectExecute)
    for n, a in name_addr.items():
        if not n.startswith('FUN_') and len(n) > 5 and n in text: out.add(a)
    return out

# split sources into functions (top-level brace blocks), keeping the comment lines just above
funcs = []
paths = []
for d in dirs:
    full = os.path.join(root, d)
    if os.path.isfile(full): paths.append(full); continue
    for dp, _, fs in os.walk(full):
        paths += [os.path.join(dp, f) for f in fs if f.endswith(('.cpp', '.h', '.inc'))]
repo_text = ''
for path in paths:
    src = open(path, errors='replace').read()
    repo_text += src
    lines = src.split('\n')
    depth, start, header = 0, None, []
    for i, l in enumerate(lines):
        code = re.sub(r'//.*', '', l)
        if depth == 0 and start is None:
            if l.strip().startswith('//'): header.append(i)
            elif l.strip() == '': header = []
        opens, closes = code.count('{'), code.count('}')
        if depth == 0 and opens > closes and start is None:
            if re.search(r'^\s*(namespace|class|struct|enum|extern)\b', code): header = []; continue
            start = header[0] if header else i
        depth += opens - closes
        if depth <= 0:
            depth = 0
            if start is not None:
                body = '\n'.join(lines[start:i + 1])
                m = re.search(r'([A-Za-z_][\w:]*)\s*\(', re.sub(r'//.*', '', '\n'.join(lines[start:start + 6])))
                funcs.append((os.path.relpath(path, root), start + 1, m.group(1) if m else '?', body))
                start = None; header = []
repo_cited = cited(repo_text)

# what each of our functions ports: named in it (f24492), or cited in its header comment or first lines
def ported_by(fname, body):
    blines = body.split('\n')
    head = '\n'.join(l for l in blines[:4]) + ' ' + fname
    return cited(head) & cited(body)
ports = defaultdict(set)
for path, line, fname, body in funcs:
    ports[fname.split('::')[-1]] |= ported_by(fname, body)
# helpers whose header does not cite the original (kept here until their comments do)
for n, a in {'move_to': 0x2421e, 'set_size': 0x24749, 'start_animation': 0x24492, 'hide': 0x24090,
             'make_actor': 0x23ce6, 'walk_to': 0x3c405, 'set_path': 0x24b72, 'destroy_sprite': 0x240f2}.items():
    ports[n].add(a)
call_re = re.compile(r'\b([A-Za-z_]\w*)\s*\(')

rows = []
for path, line, fname, body in funcs:
    mine = cited(body)
    for n in set(call_re.findall(re.sub(r'//.*', '', body))):
        mine |= ports.get(n, set())
    ported = ported_by(fname, body)
    for a in sorted(ported):
        if a not in callees: continue
        for c in callees[a]:
            if c in NOISE: continue
            ca = addr_of(c)
            if ca is None or ca in mine: continue
            if not changes(ca): continue
            rows.append((-weight(ca), 0 if ca not in repo_cited else 1, path, line, fname, a, ca, c))

rows.sort()
seen = set()
counts = defaultdict(int)
for w, never, path, line, fname, a, ca, c in rows:
    key = (a, ca)
    if key in seen: continue
    seen.add(key)
    counts[(-w, never)] += 1
    tag = ('HIGH', 'MED ', 'LOW ')[2 + w] + (' NEVER-PORTED' if never == 0 else ' not-here    ')
    print(f'{tag}\t{path}:{line}\t{fname}\t0x{a:x} {rname.get(a, "")}\tcalls 0x{ca:x} {c}\t[{module.get(ca, "")}]')
print(f'# {len(seen)} pairs: ' + ', '.join(f'{("low","med","high")[k[0]]}/{"never" if k[1]==0 else "elsewhere"} {v}' for k, v in sorted(counts.items(), reverse=True)), file=sys.stderr)
