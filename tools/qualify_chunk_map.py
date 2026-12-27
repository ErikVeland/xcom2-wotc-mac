#!/usr/bin/env python3
"""Compare all actual enabled mod compressed chunk maps with independent struct oracle.
Only aggregate results printed; no raw data extraction or protected game file edits."""
import argparse,collections,hashlib,json,pathlib,struct,subprocess,time
MAGIC=0x9e2a83c1
def exact(f,n):
 b=f.read(n)
 if len(b)!=n:raise ValueError("short read")
 return b
def oracle(p):
 with p.open("rb") as f:
  b=f.read(65536)
  if len(b)<16:return
  magic,v,h,units=struct.unpack_from("<IIIi",b)
  if magic!=MAGIC or v&65535!=845:return
  q=16+abs(units)*(2 if units<0 else 1)
  if not 0<abs(units)<=1024:raise ValueError("bad units")
  g=struct.unpack_from("<i",b,q+64)[0]
  if not 0<=g<=100:raise ValueError("bad gen")
  k=q+68+12*g+8;flags,n=struct.unpack_from("<Ii",b,k)
  if flags==0:
   if n!=0:raise ValueError("noncompressed count")
   return
  if flags not in (2,8) or n<=0:raise ValueError("flag")
  desc=[struct.unpack_from("<4i",b,k+8+i*16) for i in range(n)]
  rows=[];prevp=prevl=0;prefix=desc[0][2]-desc[0][0]
  for lo,raw,po,packed in desc:
   if lo<prevl or po<prevp or po+packed>p.stat().st_size:raise ValueError("extent")
   f.seek(po);magic,bs,bc,bu=struct.unpack("<4I",exact(f,16))
   if magic!=MAGIC or bs not in (131072,2097152) or bu!=raw:raise ValueError("shape")
   count=(raw+bs-1)//bs
   blocklist=list(struct.iter_unpack("<II",exact(f,count*8)))
   if sum(x for x,y in blocklist)!=bc or sum(y for x,y in blocklist)!=raw or 16+count*8+bc!=packed:raise ValueError("totals")
   l=lo;phys=po+16+count*8
   for x,y in blocklist:
    rows.append((l,phys,y,x));l+=y;phys+=x
   prevl=l;prevp=phys
  return (flags,n,h,desc[0][0],desc[0][2],prevl,len(rows)),rows,prefix
def main():
 p=argparse.ArgumentParser(description=__doc__);p.add_argument("manifest",type=pathlib.Path);p.add_argument("workshop",type=pathlib.Path);p.add_argument("config",type=pathlib.Path);p.add_argument("reader",type=pathlib.Path);a=p.parse_args()
 x=json.loads(a.manifest.read_text())
 if hashlib.sha256(a.config.read_bytes()).hexdigest()!=x["active_config_sha256"] or x["unresolved_active"] or x["duplicate_active"] or x["ambiguous_manifest_names"]:raise ValueError("profile changed or ambiguous")
 paths=[];witness=[];counts=collections.Counter();delta=collections.Counter()
 for r in x["records"]:
  if not r["enabled"]:continue
  if not r["id"].isdecimal():raise ValueError("identity")
  root=a.workshop/r["id"]
  if root.is_symlink() or not root.is_dir():raise ValueError("mod root")
  for f in sorted(root.rglob("*")):
   if f.suffix.lower() not in (".u",".upk",".umap") or f.is_symlink() or not f.is_file():continue
   v=oracle(f)
   if not v:continue
   header,rows,prefix=v
   paths.append(str(f));witness.extend([header,*rows]);counts[header[0]]+=1;counts[(header[0],"chunks")]+=header[1];counts[(header[0],"blocks")]+=header[-1]
   delta[(header[0],"descriptor-size-exact")]+=int(prefix==16*header[1])
 t=time.monotonic();p=subprocess.run([str(a.reader)],input="\n".join(paths)+"\n",text=True,capture_output=True,check=True)
 actual=[tuple(map(int,line.split())) for line in p.stdout.splitlines()]
 if actual!=witness:raise ValueError("native/oracle output mismatch")
 for k in sorted(counts,key=str):print(k,counts[k])
 print("prefix descriptor insertion witnesses",dict(delta))
 print("PASS exact",len(paths),"compressed packages,",len(witness)-len(paths),"physical/logical block identities; native process ms",round((time.monotonic()-t)*1000,2))
if __name__=="__main__":main()
