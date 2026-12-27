#!/usr/bin/env python3
"""Create private standalone candidate from exact tested scalar comparator.
No game executable writes or launch; default dry-run.
"""
import argparse,hashlib,re,struct
from pathlib import Path
from allocator_patch import MachO

BASE=0x100000000
START=0x1016028c0
END=0x101602930
FOLD_STUB=0x10243dd6c
BASE_SHA='660f902509cb9ea8b2fe14b3b843ac8b46b59836828a139747016ea6d0b8a769'
REGION_SHA='cfabaa1ca639a54fafccb3946b6e0969ebe0abc83da79400e331d8558c69482a'
FIXTURE_SHA='a8b9931960a62a795923fb9d0fa1de90a99ccfb7f350d6566c88f023491104b8'
CANDIDATE_SIZE=100
CALL_OFFSETS=(0x2f,0x3b)
def sha(b):return hashlib.sha256(b).hexdigest()
def verify_boundary(b,m):
    p=32;fs=None;dic=None
    for _ in range(struct.unpack_from('<I',b,16)[0]):
        cmd,n=struct.unpack_from('<II',b,p)
        if cmd==0x26:fs=struct.unpack_from('<II',b,p+8)
        if cmd==0x29:dic=struct.unpack_from('<II',b,p+8)
        p+=n
    if not fs or not dic:raise ValueError('Missing function starts/data-in-code')
    off,n=fs;p=off;addr=BASE;near=[]
    while p<off+n:
        value=0;shift=0
        while True:
            if p>=off+n or shift>63:raise ValueError('Invalid ULEB128')
            v=b[p];p+=1;value|=(v&127)<<shift
            if v<128:break
            shift+=7
        if not value:break
        addr+=value
        if START<=addr<=END:near.append(addr)
    if near!=[START,END]:raise ValueError('Unexpected interior start')
    off,n=dic
    lo=START-BASE;hi=END-BASE
    if any(a<hi and a+length>lo for a,length,k in struct.iter_unpack('<IHH',b[off:off+n])):
        raise ValueError('Unexpected data-in-code overlap')
    if any(START<addr<END for addr in m.symbols.values()):raise ValueError('Unexpected interior symbol')
    # Conservative byte-pattern scan, includes false positives. Excludes internal branches.
    text_end=next(n for vm,n,o,seg in m.segs if vm==BASE and seg==b'__TEXT' and o==0)
    for match in re.finditer(b'[\xe8\xe9]|\x0f[\x80-\x8f]',b[:text_end]):
        i=match.start();n=len(match.group())
        dst=i+n+4+struct.unpack_from('<i',b,i+n)[0]
        if lo<dst<hi and not lo<=i<hi:raise ValueError('Possible external direct branch into interior')
    short=[]
    for i in range(lo-130,hi+130):
        if lo<=i<hi:continue
        if b[i] in range(0x70,0x80) or b[i] in (0xeb,0xe0,0xe1,0xe2,0xe3):
            dst=i+2+struct.unpack_from('<b',b,i+1)[0]
            if lo<dst<hi:short.append((i+BASE,dst+BASE))
    # Exact disassembly proves this apparent branch is ModRM byte inside LEA
    # 0x10160296f: 48 8d 7d a0 (not an instruction boundary).
    if short!=[(0x101602971,0x101602913)] or b[0x160296f:0x1602973]!=bytes.fromhex('488d7da0'):
        raise ValueError('Unexpected potential short branch target')
    if any(struct.pack('<Q',a) in b for a in range(START+1,END)):
        raise ValueError('Possible absolute interior pointer')

def patch(base,fixture,full_boundary=True):
    if sha(base)!=BASE_SHA or sha(fixture)!=FIXTURE_SHA:raise ValueError('Unexpected pinned inputs')
    m=MachO(base);f=MachO(fixture);off=m.off(START,END-START);old=m.read(START,END-START)
    if sha(old)!=REGION_SHA:raise ValueError('Unexpected original region')
    if full_boundary:verify_boundary(base,m)
    start=f.symbols['_candidate_compare'];end=f.symbols['_candidate_compare_end']
    if end-start!=CANDIDATE_SIZE:raise ValueError('Unexpected fixture size')
    code=bytearray(f.read(start,CANDIDATE_SIZE))
    if code[:16]!=old[:16] or code[-11:]!=old[0x62:0x6d]:
        raise ValueError('Changed frame shape')
    for at in CALL_OFFSETS:
        if code[at]!=0xe8:raise ValueError('Unexpected relocation encoding')
        struct.pack_into('<i',code,at+1,FOLD_STUB-(START+at+5))
    code+=b'\x90'*(END-START-len(code))
    image=base[:off]+code+base[off+len(code):]
    if len(image)!=len(base) or image[:off]!=base[:off] or image[off+len(code):]!=base[off+len(code):]:
        raise ValueError('Unexpected diff')
    return bytes(image),sum(a!=b for a,b in zip(old,code))

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('base',type=Path);p.add_argument('fixture',type=Path);p.add_argument('--output',type=Path);a=p.parse_args()
    data,changed=patch(a.base.read_bytes(),a.fixture.read_bytes())
    print('base SHA',BASE_SHA,'candidate SHA',sha(data),'changed bytes',changed)
    if a.output:
        out=a.output.resolve()
        if any(i.endswith('.app') for i in out.parts) or out==a.base.resolve():raise ValueError('Refuse app bundle/overwrite')
        with out.open('xb') as f:f.write(data)
