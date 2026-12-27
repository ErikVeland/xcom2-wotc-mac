#!/usr/bin/env python3
"""Pinned actual native float registration and tail inspection; compare
finite exact-domain original C++ primitives to separate binary32 model."""
import hashlib,mmap,random,struct,subprocess,sys
binary,*probes=sys.argv[1:]
ranges={(0xb75ae9,0xb75af2):"55797277de5819a23b4b4863af62e6a2483f1f93e790bb0a0e6dbe3ba8064335",
(0xb75ee9,0xb75ef2):"1efaf2bcd5e8d427f3680cb4800f7f3a0bb64599cb819a69783ffbba66536845",
(0xb591f8,0xb59218):"07f2d49d542ea14b4581fe0c8545f9d9e84f602309a702ce25aa96f6419e4d5a",
(0xb5b428,0xb5b436):"6cc2133e506f348af76094cf0a8547e9ff1423e876a5609fc0262bd06966660c"}

with open(binary,"rb") as f:
 m=mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ)
 assert hashlib.sha256(m).hexdigest()=="850bd43e4cc3b6ef88ecde7ab7e2d80e87023bf3485d8beedad97a65654f9ef3"
 for (a,b),h in ranges.items():assert hashlib.sha256(m[a:b]).hexdigest()==h
 base=0x100000000
 slots={0x1035f7d40+245*16:0x100b59120,0x1035f7d40+250*16:0x100b5b350,0x103607d50+0x3f*16:0x100b75aa0,0x103607d50+0x44*16:0x100b75ea0}
 matches={s:[] for s in slots};p=52928;hi=p+37944000
 while True:
  p=m.find(bytes.fromhex("0f28"),p,hi)
  if p<0:break
  if m[p+7:p+9]==bytes.fromhex("0f29") and m[p+2]==m[p+9] and m[p+2]&0xc7==5:
   src=base+p+7+struct.unpack_from("<i",m,p+3)[0];dst=base+p+14+struct.unpack_from("<i",m,p+10)[0]
   if dst in slots:matches[dst].append(struct.unpack_from("<QQ",m,src-base))
  p+=1
 assert all(matches[s]==[(slots[s],0)] for s in slots)
print("PASS exact FMax/Max/two cast initializer bindings and 4 arithmetic tails")
def bits(x):return struct.unpack("<I",struct.pack("<f",x))[0]
def value(x):return struct.unpack("<f",struct.pack("<I",x))[0]
rng=random.Random(20261227)
rows=[];expected=[]
for i in range(5000):
 n=rng.randint(-16777216,16777216);a=bits(rng.randint(-1000000,1000000)/4);b=bits(rng.randint(-1000000,1000000)/4)
 if i<4:a,b=[(0,0x80000000),(0x80000000,0),(0x80000000,0x80000000),(0,0)][i]
 rows.extend((f"itof {n} 0",f"ftoi {a} 0",f"max {a} {b}"))
 expected.extend((str(bits(n)),str(int(value(a))),str(a if value(b)<=value(a) else b)))
for probe in probes:
 r=subprocess.run([probe],input="\n".join(rows)+"\n",text=True,capture_output=True,check=True)
 assert r.stdout.splitlines()==expected
 print("PASS",probe,len(rows),"exact-domain control-flow parity cases")
