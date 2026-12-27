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
shell=child((2,0),"XComShell","Class");login=method(shell,None,"Login");post=method(shell,None,"PostLogin")
local=child((1,0),"LocalPlayer","Class");unique=method(local,None,"GetUniqueNetId")
x=sources[2];b=x.payload(login[1]);memory,n=struct.unpack_from("<II",b,40);z=b[48:48+n];assert (memory,n)==(1697,1181)
def reference(at):
 r=resolve(2,struct.unpack_from("<i",z,at)[0]);return qualified(r)
assert z[:3]==b"\x14\x2d\x00" and reference(3)==qualified(login)+".bAdmin" and z[7:14]==bytes((0x28,7,82,0,130,45,1))
assert reference(14)=="Engine.GameInfo.bUsingArbitration" and z[18:23]==bytes((24,11,0,45,1)) and reference(23)=="Engine.GameInfo.bHasArbitratedHandshakeBegun"
assert z[27:30]==bytes((22,15,72)) and reference(30)==qualified(login)+".ErrorMessage"
assert z[34:36]==bytes((18,1)) and reference(36)=="Engine.GameInfo.GameMessageClass" and z[40:42]==bytes((9,0)) and reference(42)=="Engine.GameMessage.MaxedOutMessage" and z[46:48]==bytes((0,2)) and reference(48)==reference(42)
assert z[52:59]==bytes((4,42,7,146,0,119,1)) and reference(59)=="Engine.GameInfo.BaseMutator" and z[63:65]==bytes((42,22))
def tags(s,raw):
 p=4
 while True:
  n,i=struct.unpack_from("<ii",raw,p);p+=8;name=symbol((s.names[n],i))
  if name=="None":assert p==len(raw);return
  n,i,size,index=struct.unpack_from("<4i",raw,p);p+=16;k=symbol((s.names[n],i))
  if k in ("ByteProperty","StructProperty"):p+=8
  if k=="BoolProperty":size=1
  assert p+size<=len(raw);yield name,k,raw[p:p+size];p+=size
chain=[];cl=shell;defaults={"bUsingArbitration":False,"bHasArbitratedHandshakeBegun":False}
while cl:chain.append(cl);cl=sup(cl)
message=None
for cl in reversed(chain):
 s=sources[cl[0]];raw=s.payload(cl[1]);cd=struct.unpack_from("<i",raw,len(raw)-4)[0]
 for name,k,v in tags(s,s.payload(cd)):
  if name in defaults:assert k=="BoolProperty";defaults[name]=bool(v[0])
  if name=="GameMessageClass":message=resolve(cl[0],struct.unpack("<i",v)[0])
assert qualified(message)=="Engine.GameMessage";s=sources[message[0]];raw=s.payload(message[1]);cd=struct.unpack_from("<i",raw,len(raw)-4)[0]
msg=None
for name,k,v in tags(s,s.payload(cd)):
 if name=="MaxedOutMessage":assert k=="StrProperty";msg=v[4:-1].decode()
assert msg
# Independently compare installed INT localisation with actual class default.
loc=(root.parent.parent/"engine/localization/int/engine.int").read_text(encoding="utf-16")
assert "MaxedOutMessage="+msg in loc
wanted=["C "+" ".join(map(qualified,(login,post,local,unique,message)))+" "+" ".join(str(int(v)) for v in defaults.values())]
for a in (0,1):
 for h in (0,1):
  rejected=a and h;wanted.append(f"L {a} {h} 0 {a} {rejected} {0 if rejected else 54} {0 if rejected else 82}"+(" "+msg if rejected else ""))
for a in range(3):
 for h in range(3):wanted.append(f"N {a} {h} {int(a!=2 and h!=2)}")
pr=subprocess.Popen([str(reader)]+[str(s.path) for s in sources],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
try:
 out=[]
 while True:
  line=pr.stdout.readline().decode().strip()
  if not line:raise ValueError(pr.stderr.read().decode())
  if line.startswith("D "):
   i,flag,lo,po,u,c=map(int,line.split()[1:]);s=sources[i];j=lo//s.bs
   assert flag==65536 and lo==j*s.bs and po==s.offsets[j] and (c,u)==s.rows[j]
   b=pr.stdout.read(c);s.f.seek(po);assert b==s.f.read(c)
   pr.stdin.write(b"OK\n"+s.block(j));pr.stdin.flush();continue
  out.append(line)
  if line=="P":break
 assert [line for line in out if line.startswith(("C ","L ","N "))]==wanted,(out,wanted)
 pr.stdin.close();assert pr.wait(timeout=10)==0
 print(*out,sep="\n");print("PASS actual source Login first branch, short circuit, CDO/INT rejection and native server route truth table")
finally:
 if pr.poll() is None:pr.kill();pr.wait()
 for s in sources:s.f.close()
