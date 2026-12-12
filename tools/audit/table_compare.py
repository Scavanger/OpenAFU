import json,struct,re,bisect,sys
OFF=0x7ff0000
def load(fn):
  d=open(fn,'rb').read(); assert d[:4]==b'AFS4'; n=struct.unpack_from('<I',d,4)[0]; p=8; pages={}
  for i in range(n):
    a=struct.unpack_from('<I',d,p)[0]; h=d[p+4]; p+=5
    if h: pages[a]=d[p:p+4096]; p+=4096
  return pages
def region(pages,lo,hi):
  # bytes ghidra lo..hi
  out=bytearray()
  for g in range(lo,hi):
    a=g+OFF; pg=pages.get(a&~0xfff)
    out.append(pg[a&0xfff] if pg else 0)
  return bytes(out)
states=[load(f) for f in sys.argv[1:]]
LO,HI=0x100000,0x240000
mems=[region(s,LO,HI) for s in states]
labels=sorted(int(l[4:],16) for l in open('labels.txt'))
tabs=json.load(open('tables.json'))
def num(x):
  try:
    if x.startswith("'"): return ord(x[1])
    return int(x,0)
  except: return None
def sizes(t):
  ty=t['type']
  if re.search(r'int8|uint8_t|char\b',ty): return [1]
  if re.search(r'int16',ty): return [2]
  if re.search(r'\bint\b|int32|uint32|unsigned',ty): return [4,2,1]
  return [4,2,1]
for t in tabs:
  vals=[num(x) for x in t['toks']]
  if not vals or any(v is None for v in vals):
    nums=[v for v in vals if v is not None]
    print(f"SKIP {t['file']}:{t['line']} {t['name']} (non-numeric values)"); continue
  n=len(vals); found=None
  for s in sizes(t):
    fmt={1:'b',2:'h',4:'i'}[s]
    try: pat=b''.join(struct.pack('<'+fmt.upper() if v>=0 and v>=2**(8*s-1) else '<'+fmt, v) for v in vals[:min(n,8)])
    except struct.error: continue
    if len(set(vals[:min(n,8)]))<=1 and n>1: pass
    hits=[]; m=mems[-1]; i=m.find(pat)
    while i!=-1 and len(hits)<20: hits.append(i+LO); i=m.find(pat,i+1)
    if hits: found=(s,hits); break
  if not found:
    print(f"NOTFOUND {t['file']}:{t['line']} {t['name']} n={n} addr={t['addrs'][:2]}"); continue
  s,hits=found
  pref=[int(a,16) for a in t['addrs']]
  hit=hits[0]
  if pref:
    near=[h for h in hits if any(abs(h-p)<0x200 for p in pref)]
    if near: hit=near[0]
  L=n*s; fmt={1:'b',2:'h',4:'i'}[s]
  # compare all values in each state
  mism=[]
  for k,m in enumerate(mems):
    for j,v in enumerate(vals):
      o=hit-LO+j*s
      got=struct.unpack_from('<'+fmt,m,o)[0]
      if (got-v)%(2**(8*s))!=0: mism.append((k,j,v,got))
  ni=bisect.bisect_right(labels,hit+L-1)
  nxt=labels[ni] if ni<len(labels) else None
  extra=(nxt-(hit+L)) if nxt else None
  flag=''
  if extra is not None and extra>=s: flag+=f' LONGER? next label {nxt:#x} is {extra} bytes past our end'
  if mism: flag+=f' MISMATCH {len(mism)} e.g. {mism[:4]}'
  amb=' (ambiguous %d hits)'%len(hits) if len(hits)>1 else ''
  print(f"{'FLAG' if flag else 'ok  '} {t['file']}:{t['line']} {t['name']} n={n} size={s} at {hit:#x}{amb}{flag}")
  if 'LONGER' in flag:
    m=mems[-1]; more=[struct.unpack_from('<'+fmt,m,hit-LO+L+j*s)[0] for j in range(min(extra//s,24))]
    print('      following:',more)
