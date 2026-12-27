#!/usr/bin/env python3
"""Independent private exact mixed-owner/import path + compiled texture resource witness."""
from inspect_shader_material_binding import *
class Outer(Map):
 def __init__(self,p,decoder):
  self.path=p;self.decoder=decoder;self.f=p.open("rb");tag,bs,packed,raw=struct.unpack("<4I",self.f.read(16));assert tag==0x9e2a83c1 and bs==2097152
  rows=list(struct.iter_unpack("<II",self.f.read(8*((raw+bs-1)//bs))));at=self.f.tell();self.raw=raw;self.prefix=b"";self.rows=[];self.cache=collections.OrderedDict();lo=0
  for c,u in rows:self.rows.append((lo,at,u,c));at+=c;lo+=u
  assert at==p.stat().st_size and lo==raw
  h=struct.unpack_from("<I",self.read(0,12),8)[0];head=b"".join(self.read(i,min(1024*1024,h-i)) for i in range(0,h,1024*1024));assert hashlib.sha256(head).hexdigest()=="a94769bae5ae4ea1978cb92770496a8b40a8c9acace05c0faa9795431d2bf78b";self.im,self.ex=metadata(head)
  _,q=read_name(head,12);_,nn,no,ne,eo,ni,io,dep,*_=struct.unpack_from("<I11i",head,q);self.names=[];j=no
  for _ in range(nn):n,j=read_name(head,j);self.names.append(n);j+=8
  self.extents={};j=eo
  for r in range(1,ne+1):size,off,fl,net=struct.unpack_from("<4i",head,j+32);self.extents[r]=(off,size);j+=68+4*net
  assert j==dep
def path(m,r):
 out=[]
 while r:
  assert len(out)<32;o,n,c=(m.im if r<0 else m.ex)[r];out.append(n);r=o
 return tuple(reversed(out))
def resolve(m,r,t,kind):
 key=path(m,r);match=[j for j,(o,n,c) in t.ex.items() if n==key[-1] and t.class_name(j)=="Engine."+kind and path(t,j)==key]
 assert len(match)==1;return match[0]
if __name__=="__main__":
 root,decoder,probe=map(pathlib.Path,sys.argv[1:]);m=Map(root/"xpack_shell_intro.upk",decoder);t=Outer(root/"xcomgame.upk",decoder);sources=[m,t]
 ref=next(r for r,(o,n,c) in m.ex.items() if nm(n)=="AdventFloorDetailsA" and m.class_name(r)=="Engine.MaterialInstanceConstant");b=m.read(*m.extents[ref]);p=4;parent=0
 for k,kind,v in tags(b,4,m.names):
  if k=="Parent":parent=struct.unpack("<i",v)[0]
  p+=24+len(v)+(8 if kind in ("StructProperty","ByteProperty") else 0)
 p+=8;assert b[p:p+8]==bytes(8);n=struct.unpack_from("<I",b,p+32)[0];refs=struct.unpack_from("<"+"i"*n,b,p+36)
 parentRef=resolve(m,parent,t,"Material");wanted=[f"PARENT {ref} {parent} {parentRef}"];pb=t.read(*t.extents[parentRef])
 for k,kind,v in tags(pb,4,t.names):
  if k!="Expressions":continue
  n=struct.unpack_from("<I",v)[0];assert len(v)==4+4*n
  for x in struct.unpack_from("<"+"i"*n,v,4):
   if x<=0 or t.class_name(x) not in ("Engine.MaterialExpressionTextureSampleParameter2D","Engine.MaterialExpressionTextureSampleParameterNormal"):continue
   d={k:v for k,_,v in tags(t.read(*t.extents[x]),4,t.names)}
   if "ParameterName" not in d:continue
   name=t.names[struct.unpack_from("<I",d["ParameterName"])[0]][1:].decode()
   if name in ("Damage_Normal","Damage_Diffuse"):wanted.append(f"EDITOR {name} {x} {struct.unpack('<i',d['Texture'])[0]}")
 for i,r in enumerate(refs):wanted.append(f"F {i} {r} {int(r<0)} {resolve(m,r,t,'Texture2D') if r<0 else r}")
 textureRequests={}
 for i in (0,2):
  r=resolve(m,refs[i],t,"Texture2D");b=t.read(*t.extents[r]);p=4;prop={}
  for k,kind,v in tags(b,4,t.names):
   prop[k]=(kind,v);p+=24+len(v)+(8 if kind in ("StructProperty","ByteProperty") else 0)
  p+=8;assert b[p:p+12]==bytes(12);p+=16
  count=struct.unpack_from("<I",b,p)[0];p+=4
  fmt=t.names[struct.unpack_from("<I",prop["Format"][1])[0]][1:].decode();srgb=prop.get("SRGB",("",b"\1"))[1][0];cache=t.names[struct.unpack_from("<I",prop["TextureFileCacheName"][1])[0]][1:].decode() if "TextureFileCacheName" in prop else ""
  for j in range(count):
   flag,raw,packed,off=struct.unpack_from("<4I",b,p);p+=16
   if flag==0:p+=packed
   w,h=struct.unpack_from("<2I",b,p);p+=8
   if flag!=0x21 and max(w,h)<=1024:break
  wanted.append(f"M {i} {r} {w} {h} {fmt} {srgb} {flag} {raw} {cache}".rstrip())
  assert flag==0x101 and fmt=="PF_BC5" and raw==((w+3)//4)*((h+3)//4)*16
  filename=cache.lower()+".tfc";f=(root/filename).open("rb");f.seek(off);wrapper=f.read(packed)
  magic,bs,nc,nu,pc,pu=struct.unpack_from("<6I",wrapper);assert magic==0x9e2a83c1 and nc==pc and nu==pu==raw and len(wrapper)==24+nc
  actual=wrapper[24:];pr2=subprocess.run(["/usr/bin/sandbox-exec","-p",profile,str(decoder),str(raw)],input=actual,capture_output=True,check=True,timeout=8);assert len(pr2.stdout)==raw
  textureRequests[(filename,off+24,nc,raw)]=(actual,pr2.stdout)
  wanted.append(f"MIP {i} {fingerprint(pr2.stdout)}")
 pr=subprocess.Popen([str(probe),str(m.path),str(t.path)],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE);seen=[]
 try:
  while True:
   line=pr.stdout.readline().decode().strip()
   if not line:raise ValueError(pr.stderr.read().decode())
   if line.startswith("D "):
    i,flag,lo,po,u,c=map(int,line.split()[1:]);s=sources[i];assert flag==(8 if i==0 else 65536) and (lo,po,u,c) in s.rows
    data=pr.stdout.read(c);s.f.seek(po);assert data==s.f.read(c);pr.stdin.write(b"OK\n"+s.read(lo,u));pr.stdin.flush();continue
   if line.startswith("T "):
    _,filename,off,nc,raw=line.split();key=(filename,int(off),int(nc),int(raw));assert key in textureRequests;actual,output=textureRequests.pop(key);assert pr.stdout.read(int(nc))==actual;pr.stdin.write(b"OK\n"+output);pr.stdin.flush();continue
   if line=="DONE":break
   seen.append(line)
  pr.stdin.close();assert pr.wait(timeout=15)==0 and not textureRequests;assert seen==wanted,[(a,b) for a,b in zip(seen,wanted) if a!=b][:3]
  print("\n".join(seen));print("PASS floor compiled fallback witness",hashlib.sha256("\n".join(seen).encode()).hexdigest())
 finally:
  if pr.poll() is None:pr.kill();pr.wait()
