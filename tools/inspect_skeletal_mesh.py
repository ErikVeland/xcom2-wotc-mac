#!/usr/bin/env python3
"""Independent exact skeleton, index/chunk and skin influence witness."""
import math
from inspect_material_graph import MaterialGraphOracle
from inspect_diffuse_resources import *
class SkeletalOracle(MaterialGraphOracle):
 def witness(self,m):
  refs=set()
  for row in ComponentOracle.witness(self,m):
   q=row.split()
   if q[:2]==["V","SkeletalMesh"] and int(q[9])>0:refs.add(int(q[9]))
  rows=[]
  for r in sorted(refs):
   off,size=m.extents[r];b=m.read(off,size);p=4
   for f,k,v in tags(b,4,m.names):p+=24+len(v)+(8 if k in ("StructProperty","ByteProperty") else 0)
   p+=8+28;nmats=struct.unpack_from("<I",b,p)[0];p+=4+nmats*4+24;nb=struct.unpack_from("<I",b,p)[0];p+=4;boneOffset=p
   bones=list(struct.iter_unpack("<3i7f3i",b[p:p+nb*52]));p+=nb*52
   boneRows=[];children=[0]*nb
   for j,q in enumerate(bones):
    name,num,flags,*floats,nchild,parent,trailer=q
    assert trailer==-1 and (parent==0 if not j else parent<j) and abs(sum(x*x for x in floats[:4])-1)<.002
    if j:children[parent]+=1
    boneRows.append(f"B {m.names[name][1:].decode()} {num} {parent} {nchild}")
   assert children==[q[-3] for q in bones]
   depth,lod,ns=struct.unpack_from("<3I",b,p);assert lod==1;p+=12
   sections=[struct.unpack_from("<HHIIB",b,p+i*13) for i in range(ns)];p+=13*ns
   flags,width,stride,count=struct.unpack_from("<IBII",b,p);assert flags==1 and width==stride and width in (2,4);p+=13;indexOffset=p
   idx=struct.unpack_from("<"+("H" if width==2 else "I")*count,b,p);p+=stride*count
   active=struct.unpack_from("<I",b,p)[0];p+=4+2*active;nc=struct.unpack_from("<I",b,p)[0];p+=4
   chunks=[];chunkRows=[]
   for _ in range(nc):
    base,rigid,soft,n=struct.unpack_from("<4I",b,p);assert rigid==soft==0;p+=16
    bm=struct.unpack_from("<"+"H"*n,b,p);p+=2*n;nr,ns,mx=struct.unpack_from("<3I",b,p);p+=12;chunks.append((base,nr,ns,mx,bm))
    chunkRows.append(f"C {base} {nr} {ns} {mx}"+"".join(f" {i}" for i in bm))
   sz,nv,req=struct.unpack_from("<3I",b,p);assert sz==0;p+=12+req
   assert struct.unpack_from("<4I",b,p)==(0,0,0,off+p+16);p+=16
   uv,gpuuv,full,packed=struct.unpack_from("<4I",b,p);assert uv==gpuuv and packed==1;p+=16
   assert struct.unpack_from("<6f",b,p)==(1.,1.,1.,0.,0.,0.);p+=24
   st,n=struct.unpack_from("<2I",b,p);assert nv==n and st==28+uv*(8 if full else 4);p+=8;vertexOffset=p
   vertexBytes=b[p:p+st*n];p+=st*n;witness=bytearray()
   for base,nr,ns,mx,bm in chunks:
    for j in range(base,base+nr+ns):
     v=vertexBytes[j*st:(j+1)*st];ids=v[8:12];weights=v[12:16];assert sum(weights)==255 and sum(x>0 for x in weights)<=mx
     assert all(math.isfinite(x) for x in struct.unpack_from("<3f",v,16))
     for i,w in zip(ids,weights):witness.extend(struct.pack("<II",bm[i] if w else 0,w))
   for mat,ch,first,tri,sort in sections:
    assert not sort;base,nr,ns,mx,bm=chunks[ch];assert all(base<=i<base+nr+ns for i in idx[first:first+3*tri])
   rows.append(f"S {r} {nb} {depth} {len(sections)} {nc} {nv} {count} {width} {uv} {full} {st} {boneOffset} {indexOffset} {vertexOffset} {fingerprint(vertexBytes)} {fingerprint(b[p:])}")
   rows.extend(boneRows);rows.extend(f"L {mat} {ch} {first} {tri}" for mat,ch,first,tri,sort in sections);rows.extend(chunkRows);rows.append(f"W {fingerprint(witness)}")
  return rows,{}
 def verify(self,m,probe):
  wanted,_=self.witness(m);observed=[];sources=[*self.sources,m]
  pr=subprocess.Popen([str(probe),*[str(s.path) for s in sources],str(m.path.parent)],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
  try:
   while True:
    line=pr.stdout.readline().decode().strip()
    if not line:raise ValueError(pr.stderr.read().decode())
    if line.startswith("D "):
     i,flag,lo,po,u,c=map(int,line.split()[1:]);src=sources[i];assert flag==(8 if i==3 else 65536) and (lo,po,u,c) in src.rows
     data=pr.stdout.read(c);src.f.seek(po);assert data==src.f.read(c);pr.stdin.write(b"OK\n"+src.read(lo,u));pr.stdin.flush();continue
    if line=="P":break
    observed.append(line)
   pr.stdin.close();assert pr.wait(timeout=20)==0
   assert observed==wanted,[(a,b) for a,b in zip(observed,wanted) if a!=b][:3]
   mesh=[s.split() for s in observed if s.startswith("S ")]
   print(m.path.stem,"PASS actual skin meshes",len(mesh),"reference bones",sum(int(s[2]) for s in mesh),"vertices",sum(int(s[6]) for s in mesh),"triangles",sum(int(s[7]) for s in mesh)//3,"bone chunks",sum(int(s[5]) for s in mesh))
   print("skin witness SHA256",hashlib.sha256("\n".join(observed).encode()).hexdigest())
  finally:
   if pr.poll() is None:pr.kill();pr.wait()
if __name__=="__main__":
 root,decoder,probe=map(pathlib.Path,sys.argv[1:]);g=SkeletalOracle(root,decoder)
 for key in expected:g.verify(Map(root/(key+".upk"),decoder),probe)
