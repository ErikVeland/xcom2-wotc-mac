#!/usr/bin/env python3
"""Independent selected original floor expression/override/reflection witness."""
from inspect_shader_material_binding import *
if __name__=="__main__":
 root,decoder,probe=map(pathlib.Path,sys.argv[1:]);path=root/"refshadercache-pc-d3d-sm4.upk";expected[path.stem]=("31d6216db8e4d88421253299d1dc2d01a7ef90ed72cd205aa1355211c1e2fd12","bc457b6577cd9f1879b84057d69725be6ec5e5d017eab406f11615b22444780e")
 cache=Map(path,decoder);m=Map(root/"xpack_shell_intro.upk",decoder);sources=[cache,m];idx,keys,sizes=directory(cache)
 ref=next(r for r,(owner,n,c) in m.ex.items() if nm(n)=="AdventFloorDetailsA" and m.class_name(r)=="Engine.MaterialInstanceConstant");raw=m.read(*m.extents[ref]);p=4;ov=[]
 for f,k,v in tags(raw,4,m.names):
  if f.endswith("ParameterValues"):
   q=4
   for _ in range(struct.unpack_from("<I",v)[0]):
    name=None;val=None
    for f2,k2,v2 in tags(v,q,m.names):
     if f2=="ParameterName":name=m.names[struct.unpack_from("<I",v2)[0]][1:].decode()
     if f2=="ParameterValue":val=struct.unpack("<"+"I"*(len(v2)//4),v2)
     q+=24+len(v2)+(8 if k2 in ("StructProperty","ByteProperty") else 0)
    q+=8;ov.append("O "+f[:-6]+" "+name+" "+" ".join(map(str,val)))
   assert q==len(v)
  p+=24+len(v)+(8 if k in ("StructProperty","ByteProperty") else 0)
 p+=8;matches=[]
 for size in sizes:
  if size>len(raw)-p:continue
  try:key,k=keyparse(raw[-size:],m.names)
  except (ValueError,struct.error):continue
  if k==size:matches.extend(keys.get(key,[]))
 assert len(matches)==1
 start,factories=matches[0];b=cache.read(start,65536);key,q=keyparse(b,cache.names);end=struct.unpack_from("<I",b,q+8)[0];q+=12
 n=struct.unpack_from("<I",b,q)[0];q+=4+32*n;n=struct.unpack_from("<I",b,q)[0];q+=4
 for _ in range(n):n2=struct.unpack_from("<I",b,q)[0];q+=4+n2*32+8
 wanted=[f"H {ref} {start} {start+q} {end}"];q+=16;length=struct.unpack_from("<I",b,q)[0];q+=4+length
 _,length=keyparse(b[q:],cache.names);q+=length
 namesByIndex={};textureOverrides={r.split()[2]:int(r.split()[3]) for r in ov if r.startswith("O TextureParameter ")}
 for kind,words in (("VectorParameter",4),("ScalarParameter",1),("TextureParameter",1)):
  n=struct.unpack_from("<I",b,q)[0];q+=4
  for i in range(n):
   t,tn,name,nn=struct.unpack_from("<4I",b,q);assert tn==nn==0 and cache.names[t][1:].decode()=="FMaterialUniformExpression"+kind;q+=16
   value=struct.unpack_from("<"+"I"*words,b,q);q+=words*4;wanted.append(f"U {kind} {i} {cache.names[name][1:].decode()} "+" ".join(map(str,value)))
   if kind=="TextureParameter":namesByIndex[i]=cache.names[name][1:].decode()
 assert b[q:end-start]==bytes(72)+struct.pack("<I",3);wanted.extend(ov)
 for t,guid in factories["FLocalVertexFactory"]:
  name,at,size=idx[guid];d=cache.read(at,size)
  for off in struct.unpack_from("<"+"I"*struct.unpack_from("<I",d,28)[0],d,32):
   if d[off:off+4]!=b"RDEF":continue
   r=d[off+8:off+8+struct.unpack_from("<I",d,off+4)[0]];n,ro,target=struct.unpack_from("<3I",r,8)
   if target>>16!=0xffff:continue
   textureSlots=[];bufferSlots={}
   for j in range(n):
    s,ty,_,_,_,slot,count,_=struct.unpack_from("<8I",r,ro+j*32);label=r[s:r.index(0,s)].decode();wanted.append(f"R {cache.names[t][1:].decode()} {label} {ty} {slot} {count}")
    if ty==0:bufferSlots[label]=slot
    if ty==2:
     i=int(label.removeprefix("PixelTexture2D_"));name2=namesByIndex[i];textureSlots.append(f"T {cache.names[t][1:].decode()} {slot} {i} {name2} {textureOverrides.get(name2,0)}")
   no,co=struct.unpack_from("<II",r)
   for j in range(no):
    name,n,vo,size,flags,kind=struct.unpack_from("<6I",r,co+j*24);buffer=r[name:r.index(0,name)].decode()
    for k in range(n):
     name,off,size,flags,ty,default=struct.unpack_from("<6I",r,vo+k*24)
     if flags&2:wanted.append(f"V {cache.names[t][1:].decode()} {buffer} {bufferSlots.get(buffer,4294967295)} {r[name:r.index(0,name)].decode()} {off} {size} {flags}")
   wanted.extend(textureSlots)
 pr=subprocess.Popen([str(probe),str(path),str(m.path)],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE);seen=[]
 try:
  while True:
   line=pr.stdout.readline().decode().strip()
   if not line:raise ValueError(pr.stderr.read().decode())
   if line.startswith("D "):
    i,flag,lo,po,u,c=map(int,line.split()[1:]);s=sources[i];assert flag==8 and (lo,po,u,c) in s.rows
    data=pr.stdout.read(c);s.f.seek(po);assert data==s.f.read(c);pr.stdin.write(b"OK\n"+s.read(lo,u));pr.stdin.flush();continue
   if line=="P":break
   seen.append(line)
  pr.stdin.close();assert pr.wait(timeout=15)==0;assert seen==wanted,[(a,b) for a,b in zip(seen,wanted) if a!=b][:3]
  print("\n".join(seen));print("PASS exact floor uniform witness",hashlib.sha256("\n".join(seen).encode()).hexdigest())
 finally:
  if pr.poll() is None:pr.kill();pr.wait()
