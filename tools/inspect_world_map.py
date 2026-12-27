#!/usr/bin/env python3
"""Read-only independent map envelope and selected object payload oracle.
No world/game process launched and no installed content written."""
import hashlib, pathlib, struct, subprocess,sys,collections
from qualify_chunk_map import oracle
from qualify_cross_package import metadata,import_path,read_name
profile='(version 1)(allow default)(deny network*)(deny file-write*)(deny file-read* (subpath "/Users/veland") (subpath "/Volumes/Media") (subpath "/Volumes/Games/SteamLibrary"))'
expected={
"xcomshell":("49a83432ca2304823855c106b48f6bd38343618fd7891253f2409bb440af58fb","746a10117f60bdc45cc3431330aad8b698053c91116db6e5d74c2be6dfb95a0f"),
"xpack_shell_intro":("0262a12f9bb165e9858fd037c050aee1038bda2b59d49269bc7c2049799818ae","feca0d0df6b5faf9cea8f4dfd8ce2f89a564077393b2f9ab36a2c94a17954dd5")}
def nm(n):return n[0][1:].decode("ascii",errors="replace")
class Map:
 def __init__(self,path,decoder):
  self.path=path;self.decoder=decoder;self.f=path.open("rb")
  assert hashlib.file_digest(path.open("rb"),"sha256").hexdigest()==expected[path.stem][0]
  h,self.rows,delta=oracle(path);flag,ns,self.header,firstl,firstp,self.raw,nb=h
  assert flag==8 and delta==16*ns
  prefix=self.f.read(firstp);units=struct.unpack_from("<i",prefix,12)[0];q=16+abs(units)*(2 if units<0 else 1);gen=struct.unpack_from("<i",prefix,q+64)[0];k=q+68+12*gen+8
  self.prefix=prefix[:k+8]+prefix[k+8+16*ns:];assert len(self.prefix)==firstl
  self.cache=collections.OrderedDict()
  head=self.read(0,self.header);assert hashlib.sha256(head).hexdigest()==expected[path.stem][1]
  self.im,self.ex=metadata(head)
  _,q=read_name(head,12);_,nn,no,ne,eo,ni,io,dep,*_=struct.unpack_from("<I11i",head,q)
  self.names=[];p=no
  for _ in range(nn):
   n,p=read_name(head,p);self.names.append(n);p+=8
  self.extents={};p=eo
  for r in range(1,ne+1):
   size,off,flags,net=struct.unpack_from("<4i",head,p+32);self.extents[r]=(off,size);p+=68+4*net
  assert p==dep
 def read(self,off,n):
  assert 0<=off<=self.raw-n and n<=8*1024*1024;out=bytearray()
  if off<len(self.prefix):
   count=min(n,len(self.prefix)-off);out.extend(self.prefix[off:off+count]);off+=count;n-=count
  for i,(lo,po,u,c) in enumerate(self.rows):
   if n==0:break
   if not lo<=off<lo+u:continue
   if i not in self.cache:
    self.f.seek(po);compressed=self.f.read(c);assert len(compressed)==c and c!=u
    pr=subprocess.run(["/usr/bin/sandbox-exec","-p",profile,str(self.decoder),str(u)],input=compressed,capture_output=True,check=True,timeout=8)
    assert len(pr.stdout)==u;self.cache[i]=pr.stdout
    if len(self.cache)>4:self.cache.popitem(last=False)
   self.cache.move_to_end(i);take=min(n,lo+u-off);out.extend(self.cache[i][off-lo:off-lo+take]);off+=take;n-=take
  assert n==0;return bytes(out)
 def obj(self,r):
  if r==0:return "None"
  if r<0:return ".".join(nm(n) for n in import_path(self.im,r))
  o,n,c=self.ex[r];return (self.obj(o)+"." if o else "")+nm(n)+(f"#{n[1]}" if n[1] else "")
 def class_name(self,r):
  cl=self.ex[r][2]
  if cl<0 and import_path(self.im,cl) is None:return "unresolved"
  return self.obj(cl)
 def witness(self):
  roots={}
  for r,(outer,n,cl) in self.ex.items():
   name=nm(n)
   if name in ("TheWorld","PersistentLevel","WorldInfo") and self.class_name(r) in ("Engine.World","Engine.Level","Engine.WorldInfo"):
    assert name not in roots;roots[name]=r
  assert set(roots)=={"TheWorld","PersistentLevel","WorldInfo"}
  w,l,i=(roots[k] for k in ("TheWorld","PersistentLevel","WorldInfo"))
  assert self.ex[w][0]==0 and self.ex[l][0]==w and self.ex[i][0]==l and self.ex[i][1][1]==1
  rows=["H "+expected[self.path.stem][1]]
  blobs=[]
  for r in (w,l,i):
   off,size=self.extents[r];b=self.read(off,size);blobs.append(b)
   rows.append(f"E {r} {self.ex[r][0]} {off} {size} {hashlib.sha256(b).hexdigest()}")
  for b in blobs[:2]:
   idx,num=struct.unpack_from("<ii",b,4);assert self.names[idx]==b"\x01None" and num==0
  assert struct.unpack_from("<i",blobs[0],12)[0]==l
  own,count=struct.unpack_from("<ii",blobs[1],12);assert own==l and 2<=count<=65536
  actors=struct.unpack_from("<"+"i"*count,blobs[1],20)
  live=[a for a in actors if a];assert actors[:2]==(i,0) and len(set(live))==len(live)
  assert all(a>0 and self.ex[a][0]==l and self.ex[a][2]!=0 for a in live)
  rows.append(f"R {w} {l} {i} {count} {count-len(live)}")
  b=blobs[2];assert len(b)==342
  p=26
  def tag_name(want):
   nonlocal p
   i,num=struct.unpack_from("<ii",b,p);assert num==0 and self.names[i]==b"\x01"+want.encode();p+=8
  def tag(field,kind,size):
   nonlocal p
   tag_name(field);tag_name(kind);assert struct.unpack_from("<ii",b,p)==(size,0);p+=8
  tag("bPathsRebuilt","BoolProperty",0);assert b[p]==1;p+=1
  tag("VisGroupData","ObjectProperty",4);vis=struct.unpack_from("<i",b,p)[0];p+=4
  assert vis>0 and self.ex[vis][0]==i and self.class_name(vis)=="Engine.XComVisGroupData"
  tag("WorldPostProcessChain","ObjectProperty",4);post=struct.unpack_from("<i",b,p)[0];p+=4
  assert post>0 and self.class_name(post)=="Engine.PostProcessChain"
  tag("PhysicsProperties","StructProperty",138);tag_name("PhysXSceneProperties");p+=138
  tag("bDirtyComponents","BoolProperty",0);assert b[p]==0;p+=1
  tag("Tag","NameProperty",8);tag_name("WorldInfo");tag_name("None");assert p==len(b)
  rows.append(f"W {vis} {post} 138")
  rows.extend("A "+str(a) for a in actors);rows.append("N 3 rejected transient invalid world graphs");rows.append("P")
  return rows
 def verify(self,probe):
  expected_rows=self.witness();observed=[]
  proc=subprocess.Popen([str(probe),str(self.path)],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
  try:
   while True:
    line=proc.stdout.readline().decode().strip()
    if not line:raise ValueError(proc.stderr.read().decode())
    if line.startswith("D "):
     flag,lo,po,u,c=map(int,line.split()[1:])
     assert flag==8 and (lo,po,u,c) in self.rows
     data=proc.stdout.read(c);self.f.seek(po);assert data==self.f.read(c)
     decoded=self.read(lo,u);proc.stdin.write(b"OK\n"+decoded);proc.stdin.flush()
     continue
    observed.append(line)
    if line=="P":break
   proc.stdin.close();assert proc.wait(timeout=10)==0
   assert observed==expected_rows
   print(self.path.stem,"PASS exact canonical world roots, selected payload SHA256 and entire actor roster")
   print(*observed[:6],sep="\n")
   print("actor roster witness SHA256",hashlib.sha256("\n".join(observed).encode()).hexdigest())
  finally:
   if proc.poll() is None:proc.kill();proc.wait()
def config_witness(root,generated):
  files=(root.parent.parent/"engine/config/baseengine.ini",root.parent/"config/defaultengine.ini",generated)
  hashes=("9cb34f8294396771d7e7cdbdbfc3b54ffcc05a7727025f00885a48bb3b78a435","e311f2bb7abb620bddc5e636c9fc3f33e66e78214c2506c192a7d6abf2bdda4d","19c79cf816e221af5e56bba14b273151763dc75b3a0d4613d64b963905b73600")
  wanted=(("Entry","Entry"),("XComShell","XComShell"),("XComShell","XPACK_Shell_Intro"))
  for path,h,values in zip(files,hashes,wanted):
   data=path.read_bytes();assert hashlib.sha256(data).hexdigest()==h
   section="";selected={}
   for line in data.decode("utf-8-sig").splitlines():
    line=line.strip()
    if line.startswith("[") and line.endswith("]"):section=line[1:-1]
    elif section=="URL" and "=" in line and not line.startswith(";"):
     k,v=line.split("=",1)
     if k in ("Map","LocalMap"):assert k not in selected;selected[k]=v
   assert tuple(selected[k] for k in ("Map","LocalMap"))==values
   print("config pinned Map/LocalMap",*values)
if __name__=="__main__":
 root,decoder=map(pathlib.Path,sys.argv[1:3])
 if len(sys.argv)>4:config_witness(root,pathlib.Path(sys.argv[4]))
 for name in expected:
  m=Map(root/(name+".upk"),decoder)
  if len(sys.argv)>3:m.verify(pathlib.Path(sys.argv[3]))
  else:print(name,*m.witness()[:5],sep="\n")
