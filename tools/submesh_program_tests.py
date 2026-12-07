import random,struct,sys
seed=int(sys.argv[1]); random.seed(seed)
def le(*v): return b''.join(struct.pack('<I',x&0xffffffff) for x in v)
def f2i(f): return struct.unpack('<I',struct.pack('<f',f))[0]
nv=16
types=[]  # var kinds: 0 int 1 float
vars_=b''
for i in range(nv):
    if i<8: types.append(0); vars_+=le(0, random.choice([0,1,-1,5,-7,100,3,2]))
    else: types.append(1); vars_+=le(0, f2i(random.choice([0.0,1.5,-2.25,3.0,1e10,-0.5,2.0,float('nan')])))
def operand(kind):
    r=random.random()
    if kind==0:
        if r<0.5: return (2000, random.randrange(8))
        return (0x834, random.choice([0,1,-1,2,5,-3,7]))
    else:
        if r<0.5: return (0x7d1, random.randrange(8,16))
        return (0x835, f2i(random.choice([0.0,1.0,-1.5,2.5,3.0,-0.0])))
prog=[(0x834,k%12) for k in range(60)]
for _ in range(random.randrange(10,30)):
    c=random.random(); kind=random.randrange(2)
    if c<0.35:  # compare then hide
        prog+= [operand(kind), operand(kind), (random.randrange(0x898,0x89e),0), (0x834,random.randrange(12)), (0x902,1)]
    elif c<0.55:  # arithmetic then hide result? push result then hide? results pushed; pop by hide uses value as index -> keep small: assign instead
        a=operand(kind); op=random.randrange(0x8fd,0x901)
        b=operand(kind)
        if op==0x900 and b[0] in (0x834,) and b[1]==0: b=(0x834,3)
        if op==0x900 and kind==0 and b[0]==2000: b=(0x834,2)
        prog+=[a,b,(op,0),(0x834,1),(0x901,0)]
        # discard result by assigning to var: push var then swap? just leave on stack
    elif c<0.7:
        prog+=[operand(kind),(0x8fc,0),(0x834,1),(0x901,0)]
    elif c<0.85:
        v=(2000,random.randrange(8)) if kind==0 else (0x7d1,random.randrange(8,16))
        prog+=[v,operand(kind),(0x901,0)]
    elif c<0.92:
        prog+=[(0x903,2),(0x834,99),(0x834,random.randrange(12)),(0x902,1)]  # jump over a push? 0x903 2: skip 1 instr
    else:
        prog+=[(0x7777,5)]  # unknown opcode
prog+=[(0x904,0)]
code=b''.join(le(a,b) for a,b in prog)
rec=le(0x3300,0x3400,0x3500,0x3500)
hidden=bytes(16)
def hexs(b): return b.hex()
print('3200:%s;3300:%s;3400:%s;3500:%s'%(hexs(rec),hexs(hidden),hexs(vars_),hexs(code)))
