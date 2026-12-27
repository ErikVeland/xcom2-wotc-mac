#!/usr/bin/env python3
"""Read-only proof of the exact 20-byte candidate layout. Never writes game images."""
import hashlib,re,struct,argparse
from pathlib import Path
from allocator_patch import MachO
BASE=0x100000000
FUNCTION=0x100646ec0
START=0x100646f1b
MATCH=0x100646f2f
SKIP=0x100646fa8
NEXT=0x100646ff0
BASE_SHA='35f780c42ebbfb6ee29ec8898c91b7a0c1e10c6a0c5e38ecc0cca2eed1bd8988'
ORIGINAL=bytes.fromhex('8d72ff85d20f44f28d78ff85c00f44f839fe7579')
CANDIDATE=bytes.fromhex('39c2741089c609d683fe0190777f909090909090')
def sha(b):return hashlib.sha256(b).hexdigest()
def audit(b,f):
    if sha(b)!=BASE_SHA:raise ValueError('Changed retained baseline identity')
    m=MachO(b);fixture=MachO(f);old=m.read(START,MATCH-START)
    if old!=ORIGINAL or len(CANDIDATE)!=len(old):raise ValueError('Changed exact instruction region')
    if m.read(MATCH,4)!=bytes.fromhex('85d274bd') or m.read(SKIP,6)!=bytes.fromhex('49ffc44963c8'):
        raise ValueError('Changed immediate match/skip consumers')
    if fixture.read(fixture.symbols['_length_candidate_start'],len(CANDIDATE))!=CANDIDATE:
        raise ValueError('Synthetic candidate instructions not exact')
    if START+4+struct.unpack_from('<b',CANDIDATE,3)[0]!=MATCH or START+14+struct.unpack_from('<b',CANDIDATE,13)[0]!=SKIP:
        raise ValueError('Wrong branch target')
    p=32;fs=None;dic=None
    for _ in range(struct.unpack_from('<I',b,16)[0]):
        cmd,n=struct.unpack_from('<II',b,p)
        if cmd==0x26:fs=struct.unpack_from('<II',b,p+8)
        if cmd==0x29:dic=struct.unpack_from('<II',b,p+8)
        p+=n
    if not fs or not dic:raise ValueError('Missing metadata')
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
        if FUNCTION<=addr<=NEXT:near.append(addr)
    if near!=[FUNCTION,NEXT]:raise ValueError(f'Unexpected containing function: {near}')
    off,n=dic;lo=START-BASE;hi=MATCH-BASE
    if any(a<hi and a+length>lo for a,length,k in struct.iter_unpack('<IHH',b[off:off+n])):
        raise ValueError('Data-in-code overlap')
    if any(START<addr<MATCH for addr in m.symbols.values()):raise ValueError('Interior symbol')
    text_end=next(n for vm,n,o,seg in m.segs if vm==BASE and seg==b'__TEXT' and o==0)
    long=[];short=[]
    for hit in re.finditer(b'[\xe8\xe9]|\x0f[\x80-\x8f]',b[:text_end]):
        i=hit.start();n=len(hit.group());dst=i+n+4+struct.unpack_from('<i',b,i+n)[0]
        if lo<=dst<hi and not lo<=i<hi:long.append((hex(i+BASE),hex(dst+BASE)))
    for i in range(lo-130,hi+130):
        if lo<=i<hi:continue
        if b[i] in range(0x70,0x80) or b[i] in (0xeb,0xe0,0xe1,0xe2,0xe3):
            dst=i+2+struct.unpack_from('<b',b,i+1)[0]
            if lo<=dst<hi:short.append((hex(i+BASE),hex(dst+BASE)))
    absolute=[hex(a) for a in range(START,MATCH) if struct.pack('<Q',a) in b]
    if long or short or absolute:raise ValueError(f'Potential external entries: long={long} short={short} absolute={absolute}')
    print('PASS pinned full baseline, exact candidate bytes in fixture, branch bounds, containing function metadata, no detected direct/absolute entries')
    print('region original SHA',sha(old),'candidate bytes',CANDIDATE.hex(),'fixture SHA',sha(f),'changed bytes',sum(x!=y for x,y in zip(old,CANDIDATE)))
if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('baseline',type=Path);ap.add_argument('fixture',type=Path);args=ap.parse_args()
    audit(args.baseline.read_bytes(),args.fixture.read_bytes())
