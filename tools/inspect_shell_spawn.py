#!/usr/bin/env python3
"""Private actual-data VM harness; independent physical wrapper byte oracle,
class/function/path lookup, no game process and no native behavior fabricated."""
import collections,hashlib,pathlib,struct,subprocess,sys
from qualify_cross_package import ansi,import_path,metadata,read_name,CLASS
from qualify_wotc_metadata import EXPECTED
root,reader,decoder=map(pathlib.Path,sys.argv[1:])
profile='(version 1)(allow default)(deny network*)(deny file-write*)(deny file-read* (subpath "/Users/veland") (subpath "/Volumes/Media") (subpath "/Volumes/Games/SteamLibrary"))'
aliases=["Core","Engine","XComGame"]
class Source:
 def __init__(self,name):
  self.path=root/(name.lower()+".upk");assert hashlib.file_digest(self.path.open("rb"),"sha256").hexdigest()==EXPECTED[name.lower()][0]
  self.f=self.path.open("rb");tag,self.bs,packed,self.raw=struct.unpack("<4I",self.f.read(16));assert tag==0x9e2a83c1 and self.bs==2097152
  self.rows=list(struct.iter_unpack("<II",self.f.read(8*((self.raw+self.bs-1)//self.bs))));self.offsets=[];p=self.f.tell()
  for c,u in self.rows:self.offsets.append(p);p+=c
  assert p==self.path.stat().st_size;self.cache=collections.OrderedDict()
  hdr=struct.unpack_from("<I",self.block(0),8)[0];h=self.read(0,hdr);self.im,self.ex=metadata(h)
  units=struct.unpack_from("<i",h,12)[0];q=16+abs(units)*(2 if units<0 else 1)
  _,nn,no,ne,eo,ni,io,dep,*_=struct.unpack_from("<I11i",h,q)
  self.names=[];at=no
  for _ in range(nn):
   n,at=read_name(h,at);self.names.append(n);at+=8
  assert at==io
  self.extents={};self.sup={};self.children=collections.defaultdict(list);p=eo
  for r in range(1,ne+1):
   self.sup[r]=struct.unpack_from("<i",h,p+4)[0];size,off,flags,net=struct.unpack_from("<4i",h,p+32);self.extents[r]=(off,size);p+=68+4*net
   outer,n,cl=self.ex[r];self.children[(outer,n)].append(r)
  assert p==dep
 def block(self,i):
  if i not in self.cache:
   c,u=self.rows[i];self.f.seek(self.offsets[i]);b=self.f.read(c);assert len(b)==c and c!=u
   q=subprocess.run(["/usr/bin/sandbox-exec","-p",profile,str(decoder),str(u)],input=b,capture_output=True,timeout=8)
   assert q.returncode==0 and len(q.stdout)==u;self.cache[i]=q.stdout
   if len(self.cache)>4:self.cache.popitem(last=False)
  self.cache.move_to_end(i);return self.cache[i]
 def read(self,off,n):
  assert 0<=off<=self.raw-n and n<=16*1024**2;out=bytearray()
  while n:
   i,k=divmod(off,self.bs);b=self.block(i);take=min(n,len(b)-k);assert take>0;out.extend(b[k:k+take]);off+=take;n-=take
  return out
 def payload(self,r):return self.read(*self.extents[r])
sources=[Source(n) for n in aliases]
def symbol(n):assert n[0][0]==1;return n[0][1:].decode("ascii")
def qualified(r):
 i,ref=r;s=sources[i];names=[]
 while ref:
  outer,n,cl=s.ex[ref];names.append(symbol(n));ref=outer
 return ".".join([aliases[i]]+list(reversed(names)))
def kind(i,r):
 s=sources[i];outer,n,cl=s.ex[r]
 if cl==0:
  b=s.payload(r);default=struct.unpack_from("<i",b,len(b)-4)[0]
  if default>0 and s.ex[default][2]==r and symbol(s.ex[default][1])=="Default__"+symbol(n):return (ansi("Core"),ansi("Class"))
  return None
 if cl<0:
  p=import_path(s.im,cl)
  if p and len(p)==2 and s.im[cl][2]==CLASS:return p
 return None
def resolve(i,r):
 if r>0:return i,r
 if r==0:return None
 s=sources[i];p=import_path(s.im,r);assert p and len(p)>1
 target=aliases.index(symbol(p[0]));t=sources[target];current=[0]
 for n in p[1:]:current=[q for outer in current for q in t.children[(outer,n)]]
 candidates=[q for q in current if kind(target,q)==s.im[r][2]]
 assert len(candidates)==1
 return target,candidates[0]
def child(parent,n,want):
 i,r=parent;s=sources[i];refs=s.children[(r,ansi(n))]
 if not refs:return None
 assert len(refs)==1 and kind(i,refs[0])==(ansi("Core"),ansi(want))
 return i,refs[0]
def sup(r):return resolve(r[0],sources[r[0]].sup[r[1]])
def method(cls,state,n):
 for current in (state,cls):
  while current:
   q=child(current,n,"Function")
   if q:return q
   current=sup(current)
 return None
from inspect_world_map import Map
mapped=Map(root/"xcomshell.upk",decoder)
world=next(r for r,(o,n,c) in mapped.ex.items() if o==0 and symbol(n)=="TheWorld");level=next(r for r,(o,n,c) in mapped.ex.items() if o==world and symbol(n)=="PersistentLevel");info=next(r for r,(o,n,c) in mapped.ex.items() if o==level and symbol(n)=="WorldInfo")
e=sources[1];game=child((1,0),"GameInfo","Class");shell=child((2,0),"XComShell","Class")
wanted=[]
for i,n in ((1,"BroadcastHandler"),(1,"X2LocalEnvMapManager"),(2,"XComShellController"),(2,"XComShellGRI"),(1,"Mutator"),(1,"Info")):
 c=child((i,0),n,"Class");s=sources[i];raw=s.payload(c[1]);memory,nbytes=struct.unpack_from("<II",raw,32);tail=40+nbytes;count=struct.unpack_from("<I",raw,tail+10)[0];flags=struct.unpack_from("<I",raw,tail+14+12*count)[0];q=c;actor=False
 while q:
  actor|=qualified(q)=="Engine.Actor";q=sup(q)
 wanted.append(f"F {qualified(c)} {flags} {int(actor)} {int(actor and not flags&0x2000001)}")
raw=e.payload(method(game,None,"InitGame")[1]);memory,n=struct.unpack_from("<II",raw,40);z=raw[48:48+n]
assert (memory,n)==(2281,1633);assert z[681:683]==bytes((15,0)) and z[687]==27
name,num=struct.unpack_from("<ii",z,688);assert symbol((e.names[name],num))=="ParseOption" and z[696]==0
assert qualified(resolve(1,struct.unpack_from("<i",z,697)[0]))=="Engine.GameInfo.InitGame.Options" and z[701:711]==bytes([31])+b"Mutator"+bytes([0,22])
assert z[711:715]==bytes((7,158,4,123)) and z[720:723]==bytes((31,0,22))
for value in ("","","Engine.Mutator","Foo.Bar,Baz.Qux"):wanted.append(f"M {int(not value)} 1182"+(" "+value if value else ""))
loc=(root.parent.parent/"engine/config/baseengine.ini").read_text();assert "LocalOptions=" in loc and "LocalOptions=" not in (root.parent.parent/"xcomgame/config/defaultengine.ini").read_text()
pre=method(shell,None,"PreBeginPlay");epre=method(game,None,"PreBeginPlay");init=method(shell,None,"InitGameReplicationInfo");spawn=method(shell,None,"SpawnPlayerController");gri=child((2,0),"XComShellGRI","Class")
def code(r):
 s=sources[r[0]];raw=s.payload(r[1]);n=struct.unpack_from("<I",raw,44)[0];return raw[48:48+n]
z=code(pre);assert z[0]==28 and resolve(pre[0],struct.unpack_from("<i",z,1)[0])==epre
z=code(epre);assert z[26:28]==bytes((15,1))
assert qualified(resolve(1,struct.unpack_from("<i",z,28)[0]))=="Engine.GameInfo.GameReplicationInfo"
assert z[32]==28 and qualified(resolve(1,struct.unpack_from("<i",z,33)[0]))=="Engine.Actor.Spawn" and z[37]==1 and qualified(resolve(1,struct.unpack_from("<i",z,38)[0]))=="Engine.GameInfo.GameReplicationInfoClass"
assert z[42:50]==bytes([74]*7+[22])
for k in range(len(z)):
 if z[k:k+4]==struct.pack("<i",13015):assert qualified(resolve(1,13015))=="Engine.WorldInfo.GRI"
z=code(init);assert z[:3]==bytes((15,25,1));assert qualified(resolve(1,struct.unpack_from("<i",z,9)[0]))=="Engine.GameReplicationInfo.GameClass"
received=method(gri,None,"ReceivedGameClass")
wanted.append("G "+f"{world} {level} {info} "+" ".join([qualified(pre),qualified(epre),qualified(gri),"Engine.WorldInfo.GRI","Engine.GameReplicationInfo.GameClass",qualified(shell),qualified(received),qualified(spawn)]))
pr=subprocess.Popen([str(reader),*[str(s.path) for s in sources],str(mapped.path)],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
try:
 seen=[]
 while True:
  line=pr.stdout.readline().decode().strip()
  if not line:raise ValueError(pr.stderr.read().decode())
  if line.startswith("D "):
   i,flag,lo,po,u,c=map(int,line.split()[1:])
   if i==3:
    assert flag==8 and (lo,po,u,c) in mapped.rows;raw=pr.stdout.read(c);mapped.f.seek(po);assert raw==mapped.f.read(c);out=mapped.read(lo,u)
   else:
    source=sources[i];j=lo//source.bs;assert flag==65536 and lo==j*source.bs and po==source.offsets[j] and (c,u)==source.rows[j]
    raw=pr.stdout.read(c);source.f.seek(po);assert raw==source.f.read(c);out=source.block(j)
   pr.stdin.write(b"OK\n"+out);pr.stdin.flush();continue
  print(line,flush=True)
  if line.startswith(("F ","M ","G ")):seen.append(line)
  if line=="P":break
 pr.stdin.close();assert pr.wait(timeout=10)==0;assert seen==wanted,(seen,wanted)
 print("PASS actual class spawn flags, mutator option gate and source GRI assignment")
finally:
 if pr.poll() is None:pr.kill();pr.wait()
 for source in sources:source.f.close()
 mapped.f.close()
