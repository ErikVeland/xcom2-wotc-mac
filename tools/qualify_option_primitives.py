#!/usr/bin/env python3
"""Verify pinned installed helper/result ranges and independent bounded
control-flow expansion against the original C++ option primitive model.
No proprietary code extraction or execution."""
import hashlib,mmap,random,subprocess,sys
binary,*probes=sys.argv[1:]
ranges={
(0xb5056b,0xb505c7):"f7ac88f554000527b0e1883e6c35c9d03979f5f9d9f74f8ffa04d62bf73ca8c8",
(0x50f90,0x51012):"48ac05afd022661ade4f9ee5fd262197784c0a738ac4db88f7a316f21431b47b",
(0x11dd0c0,0x11dd0e6):"68a907011265eff0406de47d61d7982308bab993d44074a650eb1a64e32c0688",
(0x1601e40,0x1601e96):"e9311cdb756eb0ea41731876fe37ec6b7aea78d068826a9d7782ca00e0f7405f",
(0xb5081e,0xb50892):"4ca2022b02b0104403a5eb239f3a0b89b8d94e40bb3d5168b2176eae54894d17",
(0xb51d87,0xb51e26):"f8a015535a59ffda17113876faf9b9b150b85aa3118083a5e9ef54cc606ba0b4",
(0x126834,0x126854):"751397d042b7364846442f419a3c9d69df97ac6b9f7816dcb69ee521526f5776",
(0x1601f70,0x1601fa1):"d2f2cd28f67518f1c720bab2b529136adb6ed8572ed4cf1ed6b3050ec6583369",
(0xb51be1,0xb51bf6):"58e632ec66c496c77fa04b9d61218e53d9c6546844802bb4b67f0d222d271b36",
(0x16028c0,0x160292d):"e1b3fbd43845c3bd588dbd02c637dfbe4824c59edfea42aa1dbe435cf6023ba7",
(0xb519d7,0xb519e6):"7c12385dcdf35e6706a4f1886e6ffa2f46ce80ed9d173c24e699f45eb930cce4",
(0xb50b8e,0xb50be4):"9677a9c65320640b99beae0f73b05f5b6537175454c0f697f6e0a4c801f119d7",
(0x101430,0x101841):"f7ecbfe22a42d151d423dda088d14695cc8ec00016c048ff5ff6251931b0d296",
(0x16022e0,0x1602334):"ca7064f728c1e889310453f8ab684d84d8b6dec83c5e9c010abea0bdc7da61b5",
(0x1602770,0x16027b0):"cde8ee36f427ca2d2c992af08dd1522ad7ed8dbe067878e99c169cd63830b3d7",
(0x164ece0,0x164ed91):"9924654ec06dc384824bbb2ed141eb2dfb18422c54976d1aa3b692a6028a175c"}
with open(binary,"rb") as f:
 m=mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ)
 assert hashlib.sha256(m).hexdigest()=="850bd43e4cc3b6ef88ecde7ab7e2d80e87023bf3485d8beedad97a65654f9ef3"
 for (a,b),h in ranges.items():assert hashlib.sha256(m[a:b]).hexdigest()==h
 assert m[0x28c948c:0x28c949e]==b"DoImportCharacter\0"
print("PASS",len(ranges),"exact helper/control flow ranges, special equality FName identity")
mask=2**32-1
def control(op,s,t,a,b):
 # Direct expansion of independently inspected x86 branches, not C++ calls.
 l=len(s)
 if op=="left":
  n=l
  if n>a:n=a
  if a<0:n=0
  return "".join(s[k] for k in range(n))
 if op=="mid":
  i=a&mask;end=(i+b)&mask
  if l<=i:i=l
  n=l
  if end<n:n=end
  if end<i:n=i
  return "".join(s[k] for k in range(i,n))
 if op=="find":
  for i in range(l):
   k=0
   while k<len(t) and i+k<l and s[i+k]==t[k]:k+=1
   if k==len(t):return str(i)
  return "-1"
 if op in ("eq","fold"):
  if op=="fold":s=s.lower();t=t.lower()
  for i in range(max(len(s),len(t))):
   if i>=len(s) or i>=len(t) or s[i]!=t[i]:return "0"
  return "1"
 if op=="decimal":return str(int(s))
 raise AssertionError(op)
rng=random.Random(20261227);rows=[];expected=[]
def add(op,s,t,a,b):
 rows.append(f'{op} {s or "~"} {t or "~"} {a} {b}')
 expected.append(control(op,s,t,a,b) or "~")
edge=[-2**31,-1,0,1,2,5,31,2**31-1]
for i in range(3000):
 s="".join(rng.choices("aAbBcC012?=",k=rng.randrange(0,32)))
 t=rng.choice([s,s[:rng.randrange(len(s)+1)],"","a","B","z",s.swapcase()])
 a,b=rng.choice(edge),rng.choice(edge)
 for op in ("left","mid","find","eq","fold"):add(op,s,t,a,b)
 add("decimal",str(rng.randrange(-2**31,2**31)),"",0,0)
for probe in probes:
 r=subprocess.run([probe],input="\n".join(rows)+"\n",text=True,capture_output=True,check=True)
 assert r.stdout.splitlines()==expected
 print("PASS",probe,len(rows),"restricted control-flow parity cases")
