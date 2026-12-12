#!/usr/bin/env python3
"""Stub audit: interface functions (override) whose body does nothing.

Lists every `... override` function in the engine sources whose body is empty, only returns a
constant ({} / 0 / false / nullptr / -1 / true), only throws NotHandled, or only logs. Each one is
a place where the original did something that the port may silently skip. The original routine is
guessed from an fXXXXX name or a 0x... address in the line or the comment after it.

usage: stubs.py [source root] > stubs.txt
"""
import os, re, sys

root = sys.argv[1] if len(sys.argv) > 1 else '.'
dirs = ['src/game', 'src/platform']
CONST = r'(?:\{\}|0|0u|false|true|nullptr|-1|std::nullopt|""|std::string\(\)|0x[0-9a-f]+)'
pat_override = re.compile(r'override\s*(?:const\s*)?\{(.*)$')
rows = []
for d in dirs:
    for dp, _, fs in os.walk(os.path.join(root, d)):
        for f in fs:
            if not f.endswith(('.h', '.cpp', '.inc')): continue
            path = os.path.join(dp, f)
            lines = open(path, errors='replace').read().split('\n')
            for i, line in enumerate(lines):
                if 'override' not in line: continue
                # gather the body (up to 6 lines)
                j = i; text = line
                while text.count('{') > text.count('}') and j < i + 6:
                    j += 1; text += '\n' + lines[j]
                m = re.search(r'override\s*(?:const\s*)?\{(.*)\}', text, re.S)
                if not m: continue
                body = m.group(1)
                comment = ''
                cm = re.search(r'\}\s*//(.*)$', text)
                if cm: comment = cm.group(1).strip()
                b = re.sub(r'//.*', '', body).strip()
                b = re.sub(r'\(void\)\s*\w+\s*;', '', b).strip()
                kind = None
                if b == '' : kind = 'empty'
                elif re.fullmatch(r'return\s+' + CONST + r'\s*;', b): kind = 'returns ' + re.sub(r'return\s+|;', '', b).strip()
                elif re.fullmatch(r'throw\s+NotHandled\{[^}]*\}\s*;', b): kind = 'throws NotHandled'
                elif re.fullmatch(r'(?:note|log)\([^;]*\)\s*;(?:\s*return\s+' + CONST + r'\s*;)?', b): kind = 'only logs'
                if not kind: continue
                name = re.search(r'([A-Za-z_]\w*)\s*\([^()]*\)\s*(?:const\s*)?override', text)
                name = name.group(1) if name else '?'
                addr = re.search(r'\bf([0-9a-f]{5})\b', name)
                orig = '0x' + addr.group(1) if addr else ''
                if not orig:
                    a2 = re.search(r'0x([0-9a-f]{5})\b', comment)
                    if a2: orig = '0x' + a2.group(1)
                rows.append((os.path.relpath(path, root), i + 1, name, kind, orig, comment[:90]))
rows.sort()
for r in rows:
    print('%s:%d\t%s\t%s\t%s\t%s' % r)
print('# %d stubs' % len(rows), file=sys.stderr)
