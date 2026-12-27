#!/usr/bin/env python3
"""Independent actual sequential WotC D3D SM4 shader-cache prefix oracle."""
from inspect_world_map import *
from inspect_component_preload import fingerprint
def witness(m):
 off,length=m.extents[1];head=m.read(off,25);assert head[:4]==b"\xff"*4 and head[16]==3
 total=struct.unpack_from("<I",head,21)[0];rows=[f"H {total}"];q=off+25
 def string(b,p):return b[p:b.index(b"\0",p)].decode("ascii")
 for _ in range(128):
  h=m.read(q,52);name,num=struct.unpack_from("<ii",h);assert num==0
  end,n=struct.unpack_from("<II",h,44);start=q+52+n*2
  platform,freq,size=struct.unpack("<BBI",m.read(start,6));d=m.read(start+6,size)
  assert d[:4]==b"DXBC" and size==struct.unpack_from("<I",d,24)[0]
  count=struct.unpack_from("<I",d,28)[0];chunks={}
  for at in struct.unpack_from("<"+"I"*count,d,32):
   kind,sz=struct.unpack_from("<4sI",d,at);chunks[kind]=d[at+8:at+8+sz]
  shader=chunks.get(b"SHDR",chunks.get(b"SHEX"));version,words=struct.unpack_from("<II",shader);assert words*4==len(shader)
  p=8;ni=0
  while p<len(shader):
   token=struct.unpack_from("<I",shader,p)[0];w=(token>>24)&127
   if token&0x7ff==53:w=struct.unpack_from("<I",shader,p+4)[0]
   assert w and p+w*4<=len(shader);p+=w*4;ni+=1
  r=chunks[b"RDEF"];cb,cbOff,nr,resourceOff,target,flags,creator=struct.unpack_from("<7I",r);bindings=[]
  for j in range(nr):
   a=struct.unpack_from("<8I",r,resourceOff+j*32);bindings.append("R "+string(r,a[0])+" "+" ".join(map(str,a[1:])))
  sig=[]
  for k in (b"ISGN",b"OSGN"):
   v=chunks[k];nSig,const=struct.unpack_from("<II",v);assert const==8
   for j in range(nSig):
    a=struct.unpack_from("<6I",v,8+j*24);sig.append("I "+k.decode()+" "+string(v,a[0])+" "+" ".join(map(str,a[1:])))
  rows.append(f"S {q} {end} {m.names[name][1:].decode()} {fingerprint(h[8:24])} {fingerprint(h[24:44])} {n} {platform} {freq} {size} {fingerprint(d)} {version} {ni} {len(bindings)} {len(sig)}")
  rows.extend(bindings);rows.extend(sig);q=end
 # Traverse the original directory again from its absolute entry offsets.
 q=off+25;idx={};stages=collections.Counter();types=set();headers=bytearray()
 for _ in range(total):
  h=m.read(q,52);name,num=struct.unpack_from("<ii",h);end,np=struct.unpack_from("<II",h,44);assert 0<=name<len(m.names) and num==0 and q+52<end<=off+length
  guid=h[8:24];assert guid not in idx;idx[guid]=name;types.add(name);headers.extend(h)
  at=q+52+np*2;platform,freq,sz=struct.unpack("<BBI",m.read(at,6));assert platform==3 and freq in (0,3) and at+6+sz<=end;stages[freq]+=1;q=end
 table=q;count=struct.unpack("<I",m.read(q,4))[0];q+=4;factory=set();refs=0;keys=bytearray()
 for _ in range(count):
  b=m.read(q,min(65536,off+length-q));p=16
  for width in (32,44,29,32):
   n=struct.unpack_from("<I",b,p)[0];assert n<=1024;p+=4+width*n
  ev,lv,end=struct.unpack_from("<III",b,p);assert (ev,lv)==(845,120) and q+p+12<end<=off+length;p+=12;keys.extend(b[:p])
  def links(p):
   nonlocal refs
   n=struct.unpack_from("<I",b,p)[0];p+=4
   for _ in range(n):
    name,num=struct.unpack_from("<ii",b,p);repeat=struct.unpack_from("<ii",b,p+24);assert repeat==(name,num) and num==0 and idx[b[p+8:p+24]]==name;p+=32
   refs+=n;return p
  p=links(p);nf=struct.unpack_from("<I",b,p)[0];p+=4
  for _ in range(nf):
   p=links(p);f,num=struct.unpack_from("<ii",b,p);assert num==0;factory.add(f);p+=8
  assert p<=end-q;q=end
 assert q==off+length
 rows.append(f"X {len(idx)} {stages[3]} {stages[0]} {len(types)} {table} {count} {refs} {len(factory)} {fingerprint(headers)} {fingerprint(keys)}")
 return rows
if __name__=="__main__":
 root,decoder,probe=map(pathlib.Path,sys.argv[1:]);path=root/"refshadercache-pc-d3d-sm4.upk";expected[path.stem]=("31d6216db8e4d88421253299d1dc2d01a7ef90ed72cd205aa1355211c1e2fd12","bc457b6577cd9f1879b84057d69725be6ec5e5d017eab406f11615b22444780e")
 m=Map(path,decoder);wanted=witness(m);seen=[];pr=subprocess.Popen([str(probe),str(path)],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
 try:
  while True:
   line=pr.stdout.readline().decode().strip()
   if not line:raise ValueError(pr.stderr.read().decode())
   if line.startswith("D "):
    flag,lo,po,u,c=map(int,line.split()[1:]);assert flag==8 and (lo,po,u,c) in m.rows
    data=pr.stdout.read(c);m.f.seek(po);assert data==m.f.read(c);pr.stdin.write(b"OK\n"+m.read(lo,u));pr.stdin.flush();continue
   if line=="P":break
   seen.append(line)
  pr.stdin.close();assert pr.wait(timeout=15)==0;assert seen==wanted,[(a,b) for a,b in zip(seen,wanted) if a!=b][:3]
  s=[r.split() for r in seen if r.startswith("S ")]
  print("PASS actual compiled cache records",len(s),"of",seen[0].split()[1],"DXBC bytes",sum(int(r[9]) for r in s),"instruction extents",sum(int(r[12]) for r in s),"reflection bindings",sum(int(r[13]) for r in s),"signature entries",sum(int(r[14]) for r in s))
  print("full shader directory",seen[-1])
  print("shader cache witness SHA256",hashlib.sha256("\n".join(seen).encode()).hexdigest())
 finally:
  if pr.poll() is None:pr.kill();pr.wait()
