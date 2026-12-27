#!/usr/bin/env python3
"""Independent exact normalized cooked material permutation linkage oracle."""
from inspect_shader_cache import *
from inspect_static_scene import tags
def keyparse(b,names):
 if len(b)<32:raise ValueError()
 k=16;key=[b[:16]]
 for width in (32,44,29,32):
  n=struct.unpack_from("<I",b,k)[0];k+=4
  if n>1024 or k+n*width>len(b):raise ValueError()
  a=[]
  for _ in range(n):
   i,num=struct.unpack_from("<ii",b,k)
   if not 0<=i<len(names) or num<0:raise ValueError()
   a.append((names[i],num,b[k+8:k+width]));k+=width
  key.append(tuple(a))
 return tuple(key),k
def directory(m):
 off,length=m.extents[1];total=struct.unpack("<I",m.read(off+21,4))[0];q=off+25;idx={}
 for _ in range(total):
  h=m.read(q,52);name,num=struct.unpack_from("<ii",h);end,np=struct.unpack_from("<II",h,44);assert 0<=name<len(m.names) and num==0 and q+52<end<=off+length
  guid=h[8:24];assert guid not in idx;at=q+52+np*2;platform,freq,sz=struct.unpack("<BBI",m.read(at,6));idx[guid]=(name,at+6,sz);q=end
 count=struct.unpack("<I",m.read(q,4))[0];q+=4;keys={};sizes=set()
 for _ in range(count):
  b=m.read(q,min(65536,off+length-q));key,k=keyparse(b,m.names);ev,lv,end=struct.unpack_from("<III",b,k);assert (ev,lv)==(845,120);k+=12
  sizes.add(k-12)
  def links(k):
   ns=struct.unpack_from("<I",b,k)[0];k+=4;refs=[]
   for _ in range(ns):name,num=struct.unpack_from("<ii",b,k);guid=b[k+8:k+24];assert idx[guid][0]==name;refs.append((name,guid));k+=32
   return k,refs
  k,rs=links(k);nf=struct.unpack_from("<I",b,k)[0];k+=4;factories={}
  for _ in range(nf):
   k,refs=links(k);name,num=struct.unpack_from("<ii",b,k);k+=8;factories[m.names[name][1:].decode()]=refs
  keys.setdefault(key,[]).append((q,factories));q=end
 return idx,keys,sizes
def describe_program(b):
 assert b[:4]==b"DXBC" and struct.unpack_from("<I",b,24)[0]==len(b)
 count=struct.unpack_from("<I",b,28)[0];chunks={}
 for at in struct.unpack_from("<"+"I"*count,b,32):
  kind,n=struct.unpack_from("<4sI",b,at);chunks[kind]=b[at+8:at+8+n]
 sh=chunks.get(b"SHDR",chunks.get(b"SHEX"));ver,n=struct.unpack_from("<II",sh);assert n*4==len(sh);p=8;instructions=0
 while p<len(sh):
  t=struct.unpack_from("<I",sh,p)[0];w=(t>>24)&127
  if t&0x7ff==53:w=struct.unpack_from("<I",sh,p+4)[0]
  assert w>0 and p+w*4<=len(sh);p+=w*4;instructions+=1
 nr=struct.unpack_from("<I",chunks[b"RDEF"],8)[0];ns=sum(struct.unpack_from("<I",chunks[k])[0] for k in (b"ISGN",b"OSGN"))
 return ver,instructions,nr,ns
def witness(cache,m,i,idx,keys,sizes):
 rows=[]
 for r,(owner,n,c) in m.ex.items():
  kind=m.class_name(r)
  if kind not in ("Engine.Material","Engine.MaterialInstanceConstant"):continue
  master=kind=="Engine.Material";static=False;parent=0;b=m.read(*m.extents[r]);p=4
  for f,k,v in tags(b,4,m.names):
   if f=="bHasStaticPermutationResource":static=bool(v[0])
   if f=="Parent":parent=struct.unpack("<i",v)[0]
   p+=24+len(v)+(8 if k in ("StructProperty","ByteProperty") else 0)
  p+=8;tail=b[p:];matches=[]
  if master and len(tail)>=28 and tail[:8]==bytes(8):
   key,k=keyparse(tail[12:28]+bytes(16),m.names);matches=keys.get(key,[])
  elif static:
   for n2 in sizes:
    if n2>len(tail):continue
    try:key,k=keyparse(tail[-n2:],m.names)
    except (ValueError,struct.error):continue
    if k==n2:matches.extend(keys.get(key,[]))
  chosen=matches[0][0] if len(matches)==1 else 0
  rows.append(f"M {i} {r} {int(master)} {int(static)} {parent} {len(matches)} {chosen}")
  name=nm(n)
  if name not in ("AdventFloorDetailsA","AdvAssaultRifle_MATINST"):continue
  assert chosen;factory="FLocalVertexFactory" if name=="AdventFloorDetailsA" else "FGPUSkinVertexFactory"
  for t,guid in matches[0][1][factory]:
   name,at,size=idx[guid];assert t==name;d=cache.read(at,size);ver,ni,nr,ns=describe_program(d)
   rows.append(f"S {i} {r} {factory} {cache.names[t][1:].decode()} {fingerprint(guid)} {at} {size} {fingerprint(d)} {ver} {ni} {nr} {ns}")
 return rows
if __name__=="__main__":
 root,decoder,probe=map(pathlib.Path,sys.argv[1:]);path=root/"refshadercache-pc-d3d-sm4.upk";expected[path.stem]=("31d6216db8e4d88421253299d1dc2d01a7ef90ed72cd205aa1355211c1e2fd12","bc457b6577cd9f1879b84057d69725be6ec5e5d017eab406f11615b22444780e")
 cache=Map(path,decoder);sources=[cache,*[Map(root/(key+".upk"),decoder) for key in ("xcomshell","xpack_shell_intro")]]
 idx,keys,sizes=directory(cache);wanted=[]
 for i in (1,2):wanted.extend(witness(cache,sources[i],i,idx,keys,sizes))
 seen=[];pr=subprocess.Popen([str(probe),*[str(s.path) for s in sources]],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
 try:
  while True:
   line=pr.stdout.readline().decode().strip()
   if not line:raise ValueError(pr.stderr.read().decode())
   if line.startswith("D "):
    i,flag,lo,po,u,c=map(int,line.split()[1:]);m=sources[i];assert flag==8 and (lo,po,u,c) in m.rows
    data=pr.stdout.read(c);m.f.seek(po);assert data==m.f.read(c);pr.stdin.write(b"OK\n"+m.read(lo,u));pr.stdin.flush();continue
   if line=="P":break
   seen.append(line)
  pr.stdin.close();assert pr.wait(timeout=15)==0;assert seen==wanted,[(a,b) for a,b in zip(seen,wanted) if a!=b][:3]
  for i in (1,2):
   rows=[r.split() for r in seen if r.startswith(f"M {i} ")];programs=[r.split() for r in seen if r.startswith(f"S {i} ")]
   print(sources[i].path.stem,"masters",sum(r[3]=="1" for r in rows),"exact master default",sum(r[3]=="1" and r[-2]=="1" for r in rows),"static MICs",sum(r[4]=="1" for r in rows),"exact MIC",sum(r[4]=="1" and r[-2]=="1" for r in rows),"actual selected material programs",len(programs),"DXBC bytes",sum(int(r[7]) for r in programs))
  print("material binding witness SHA256",hashlib.sha256("\n".join(seen).encode()).hexdigest())
 finally:
  if pr.poll() is None:pr.kill();pr.wait()
