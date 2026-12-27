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
expected=[]
for name in ("XComStartupGameInfo","XComMainMenuGame"):
 cls=child((2,0),name,"Class");entry=child(cls,"InitGame","Function");state=child(cls,"PendingMatch","State")
 expected += ["H "+qualified(cls)+" -> "+qualified(sup(cls)),"S "+qualified(entry)+" -> "+qualified(sup(entry))+" -> "+qualified(sup(sup(entry))),"S "+qualified(state)+" -> "+qualified(sup(state))]
 match=method(cls,state,"StartMatch");expected.append("V "+(qualified(match) if match else "unresolved"))
# Independent exact nested assignment/conditional operands and formal types.
engine=child((1,0),"GameInfo","Class");engine_init=child(engine,"InitGame","Function")
core_obj=child((0,0),"Object","Class");clamp=child(core_obj,"Clamp","Function")
engine_state=child(engine,"PendingMatch","State");start=child(engine_state,"StartMatch","Function")
def formals(r):
 s=sources[r[0]];b=s.payload(r[1]);ref=struct.unpack_from("<i",b,24)[0];args=[];ret=[]
 while ref:
  e=s.ex[ref];k=kind(r[0],ref);body=s.payload(ref);nxt,dim,flags=struct.unpack_from("<iiQ",body,12)
  if flags&0x80:
   assert dim==1
   if flags&0x400:ret.append((symbol(k[1]),bool(flags&0x100)))
   else:args.append((symbol(k[1]),bool(flags&0x100)))
  ref=nxt
 return args,ret
clamp_bytes=sources[0].payload(clamp[1]);d=struct.unpack_from("<i",clamp_bytes,44)[0];token,prec,flags=struct.unpack_from("<HBI",clamp_bytes,48+d)
assert token==251 and flags&0x400 and formals(clamp)==([("IntProperty",False)]*3,[("IntProperty",True)])
s=sources[1];b=s.payload(engine_init[1]);z=b[48:48+struct.unpack_from("<i",b,44)[0]]
assert z[0:2]==bytes((0x0f,0x01))
dest=resolve(1,struct.unpack_from("<i",z,2)[0]);assert kind(*dest)==(ansi("Core"),ansi("IntProperty"))
assert z[6:8]==bytes((251,0x1b));index,instance=struct.unpack_from("<ii",z,8);assert instance==0
option=method(engine,None,symbol((s.names[index],instance)));assert formals(option)==([("StrProperty",False),("StrProperty",False),("IntProperty",False)],[("IntProperty",True)])
assert z[16]==0 and z[21]==0x1f
null=z.index(0,22);assert z[null+1]==1 and resolve(1,struct.unpack_from("<i",z,null+2)[0])==dest
assert z[null+6:null+9]==bytes((0x16,0x25,0x01))
maximum=resolve(1,struct.unpack_from("<i",z,null+9)[0]);assert kind(*maximum)==(ansi("Core"),ansi("IntProperty")) and z[null+13]==0x16
code=s.payload(start[1])[48:];assert code[0]==7 and code[3:5]==bytes((0x2d,1))
target=struct.unpack_from("<H",code,1)[0];cond=resolve(1,struct.unpack_from("<i",code,5)[0]);assert kind(*cond)==(ansi("Core"),ansi("BoolProperty"))
deps=["T assignment dependency "+qualified(dest),"T virtual declaration "+qualified(option),"T native declaration "+qualified(clamp)+" index "+str(token),"T instance dependency "+qualified(maximum),"T conditional instance "+qualified(cond)+" target memory "+str(target)]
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
 assert [l for l in out if l.startswith(("H ","S ","V "))]==expected
 assert [l for l in out if l.startswith(("T assignment dependency ","T virtual declaration ","T native declaration ","T instance dependency ","T conditional instance "))]==deps*2
 pr.stdin.close();assert pr.wait(timeout=10)==0
 for l in out:print(l)
 print("PASS actual byte input and independent exact hierarchy/method target lookup")
 print("ordered VM trace SHA256",hashlib.sha256("\n".join(out).encode()).hexdigest())
finally:
 if pr.poll() is None:pr.kill();pr.wait()
 for s in sources:s.f.close()
