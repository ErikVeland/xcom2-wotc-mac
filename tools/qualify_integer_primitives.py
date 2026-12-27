#!/usr/bin/env python3
"""Differential integer tails: read actual x86 machine code, interpret only
the tiny supported instruction vocabulary; compare independent C++ functions.
No original code is executed or persisted. Refuses every other revision."""
import hashlib,mmap,random,subprocess,sys
binary,*probes=sys.argv[1:]
assert probes
mask=0xffffffff
def signed(x): return x if x<0x80000000 else x-0x100000000
def execute(code,stack):
    regs=[0]*8; flag_lt=flag_eq=False; p=0
    def compare(a,b):
        res=(a-b)&mask
        sf=res>>31; of=bool((a^b)&(a^res)&0x80000000)
        return bool(sf)^of,res==0
    while p<len(code):
        op=code[p]; mod=code[p+1]; dst=(mod>>3)&7; src=mod&7
        if op in (0x8b,0x03,0x3b) and mod&0xc7==0x45:
            n=stack[signed(code[p+2]|0xffffff00)]
            if op==0x8b: regs[dst]=n
            elif op==0x03: regs[dst]=(regs[dst]+n)&mask
            else: flag_lt,flag_eq=compare(regs[dst],n)
            p+=3
        elif op==0x39 and mod>>6==3:
            flag_lt,flag_eq=compare(regs[src],regs[dst]);p+=2
        elif op==0x31 and mod>>6==3:
            regs[src]^=regs[dst];p+=2
        elif op==0x0f and mod in (0x4c,0x4e) and code[p+2]>>6==3:
            dest=(code[p+2]>>3)&7;source=code[p+2]&7
            if flag_lt or (mod==0x4e and flag_eq):regs[dest]=regs[source]
            p+=3
        elif op==0x0f and mod==0x9d and code[p+2]&0xf8==0xc0:
            reg=code[p+2]&7;regs[reg]=(regs[reg]&0xffffff00)|int(not flag_lt);p+=3
        elif op==0x41 and mod==0x89 and code[p+2]&0xc7==6:
            assert p+3==len(code)
            return signed(regs[(code[p+2]>>3)&7])
        else: raise ValueError(f"unqualified x86 instruction at {p}")
    raise ValueError("no result write")
with open(binary,"rb") as f:
    m=mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ)
    assert hashlib.sha256(m).hexdigest()=="850bd43e4cc3b6ef88ecde7ab7e2d80e87023bf3485d8beedad97a65654f9ef3"
    ranges={"add":(0xb5cd08,0xb5cd11),"ge":(0xb5c548,0xb5c556),"clamp":(0xb5b327,0xb5b33d)}
    # Verified first/second/third argument evaluation output stack locations.
    # Compare the result-producing tails only, not FFrame side effects.
    offsets={"add":(-32,-28),"ge":(-32,-28),"clamp":(-36,-32,-28)}
    rng=random.Random(20261227)
    edge=[-2147483648,-2147483647,-1,0,1,15,16,24,32,2147483646,2147483647]
    import itertools
    cases=list(itertools.product(edge,repeat=3))+[tuple(rng.randrange(-2**31,2**31) for _ in range(3)) for _ in range(10000)]
    rows=[];expected=[]
    for op,(a,b) in ranges.items():
        code=m[a:b]
        print(op,"tail SHA256",hashlib.sha256(code).hexdigest())
        for values in cases:
            rows.append(op+" "+" ".join(map(str,values)))
            expected.append(execute(code,dict(zip(offsets[op],(v&mask for v in values)))))
    for probe in probes:
        r=subprocess.run([probe],input="\n".join(rows)+"\n",text=True,capture_output=True,check=True)
        assert list(map(int,r.stdout.splitlines()))==expected
        print("PASS",probe,len(rows),"actual-tail differential cases")
