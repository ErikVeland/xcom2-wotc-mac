#!/usr/bin/env python3
"""Relocate locally verified x86 allocator fixtures into exact private WotC copy.
No original executable writes, no signature changes, no extra code cave.
Only the already-tested surgical allocator and reallocator function footprints.
"""
import argparse
import hashlib
import struct
from pathlib import Path

BASE_HASH = '660f902509cb9ea8b2fe14b3b843ac8b46b59836828a139747016ea6d0b8a769'
FIXTURE_HASH = '6aad01dfea04fb1b5f82844a5de7839c8d459a11b9500e0ae7cad66516422a4e'
ALLOC = 0x101991f30
RESIZE = 0x101992010
REGIONS = (
 (ALLOC, 80, 'd4115b686ffd846706f6e853a3a1743414f9505d806eb01f7a939af2bd24a91d',
  '_candidate_alloc', '_candidate_end', 74,
  {0x1b:0x10243eb82, 0x32:0x10243dd36, 0x3f:0x10243ea56}),
 (RESIZE, 160, '5ad515822170c484458a9009d7a78c16cd7b3f50a8e10cbf390df287ae6eeee3',
  '_candidate_resize', '_candidate_resize_end', 158,
  {0x26:ALLOC, 0x3b:0x10243ea74, 0x50:0x10243ea98,
   0x58:0x101991f80, 0x64:0x10243dd36, 0x77:0x10243ecc0, 0x84:0x101991f80}),
)
def sha(b): return hashlib.sha256(b).hexdigest()

class MachO:
    def __init__(self,b):
        if len(b)<32 or b[:4] != bytes.fromhex('cffaedfe') or struct.unpack_from('<I',b,4)[0]!=0x01000007:
            raise ValueError('Expected 64-bit Intel Mach-O')
        self.b=b; self.segs=[]; self.symbols={}
        count=struct.unpack_from('<I',b,16)[0]; pos=32; sym=None
        for _ in range(count):
            cmd,size=struct.unpack_from('<II',b,pos)
            if size<8 or pos+size>len(b): raise ValueError('Invalid command extent')
            if cmd==0x19:
                name,vm,vms,off,length=struct.unpack_from('<16sQQQQ',b,pos+8)
                if off+length>len(b):raise ValueError('Invalid segment extent')
                self.segs.append((vm,length,off,name.rstrip(b'\0')))
            if cmd==2:
                sym=struct.unpack_from('<4I',b,pos+8)
            pos+=size
        if sym:
            so,n,st,sz=sym
            if so+16*n>len(b) or st+sz>len(b):raise ValueError('Invalid symbols')
            for i in range(n):
                idx,typ,sec,desc,value=struct.unpack_from('<IBBHQ',b,so+i*16)
                if 0<idx<sz and value and typ&0xe!=0:
                    end=b.find(b'\0',st+idx,st+sz)
                    if end!=-1:
                        name=b[st+idx:end].decode('utf-8','replace')
                        self.symbols[name]=value
    def off(self,addr,n):
        for vm,length,o,seg in self.segs:
            if seg==b'__TEXT' and vm<=addr and addr+n<=vm+length:
                return o+addr-vm
        raise ValueError('Not mapped in __TEXT')
    def read(self,addr,n):
        i=self.off(addr,n);return self.b[i:i+n]

def patch(base,fixture):
    if sha(base)!=BASE_HASH or sha(fixture)!=FIXTURE_HASH:
        raise ValueError('Input is not the exact pinned previously patched image and tested linked fixture')
    orig=MachO(base); f=MachO(fixture); image=bytearray(base)
    for addr,capacity,oldhash,start,end,size,relocs in REGIONS:
        old=orig.read(addr,capacity)
        if sha(old)!=oldhash:raise ValueError('Unexpected original function bytes')
        origin=f.symbols[start]
        if f.symbols[end]-origin!=size or size>capacity:raise ValueError('Unexpected code size')
        code=bytearray(f.read(origin,size))
        # Fingerprinted tested binary; offsets selected from verified call-site disassembly.
        for offset,target in relocs.items():
            if code[offset]!=0xe8 or offset+5>size:raise ValueError('Unexpected fixture call')
            struct.pack_into('<i',code,offset+1,target-(addr+offset+5))
        code+=b'\x90'*(capacity-size)
        off=orig.off(addr,capacity); image[off:off+capacity]=code
    candidate=bytes(image)
    allowed=set()
    for addr,n,*_ in REGIONS:
        off=orig.off(addr,n);allowed.update(range(off,off+n))
    if len(candidate)!=len(base) or any(i not in allowed for i,(a,b) in enumerate(zip(base,candidate)) if a!=b):
        raise ValueError('Unexpected modified bytes')
    return candidate, sum(a!=b for a,b in zip(base,candidate))

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('base',type=Path);p.add_argument('fixture',type=Path);p.add_argument('--output',type=Path)
    a=p.parse_args()
    candidate,changed=patch(a.base.read_bytes(),a.fixture.read_bytes())
    print('exact base:',BASE_HASH);print('candidate:',sha(candidate),'incremental changed bytes:',changed)
    if a.output:
        out=a.output.resolve()
        if any(x.endswith('.app') for x in out.parts) or out==a.base.resolve():raise ValueError('Refuse executable app/overwrite')
        with out.open('xb') as f:f.write(candidate)
if __name__=='__main__':main()
