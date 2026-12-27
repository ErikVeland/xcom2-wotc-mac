#!/usr/bin/env python3
"""Private lightweight installed-package/config inspection, no native build.
Retain only actual metadata/selected scalar CDO/config evidence and aggregate
instruction shape/native declarations. No original source writes or game launch."""
import collections,hashlib,pathlib,struct,subprocess,sys
from qualify_cross_package import ansi,import_path,metadata,read_name,CLASS
from qualify_wotc_metadata import EXPECTED
root,decoder,generated_config=map(pathlib.Path,sys.argv[1:4])
profile='(version 1)(allow default)(deny network*)(deny file-write*)(deny file-read* (subpath "/Users/veland") (subpath "/Volumes/Media") (subpath "/Volumes/Games/SteamLibrary"))'
aliases=("Core","Engine","XComGame")
class Source:
 def __init__(self,name):
  self.path=root/"xcomgame"/"cookedpcconsole"/(name.lower()+".upk")
  with self.path.open("rb") as f:assert hashlib.file_digest(f,"sha256").hexdigest()==EXPECTED[name.lower()][0]
  self.f=self.path.open("rb");tag,self.bs,packed,self.raw=struct.unpack("<4I",self.f.read(16));assert tag==0x9e2a83c1 and self.bs==2097152
  self.rows=list(struct.iter_unpack("<II",self.f.read(8*((self.raw+self.bs-1)//self.bs))));self.offsets=[];p=self.f.tell()
  for c,u in self.rows:self.offsets.append(p);p+=c
  assert p==self.path.stat().st_size and sum(c for c,u in self.rows)==packed and sum(u for c,u in self.rows)==self.raw
  self.cache=collections.OrderedDict()
  hdr=struct.unpack_from("<I",self.block(0),8)[0];h=self.read(0,hdr);self.im,self.ex=metadata(h)
  _,q=read_name(h,12);_,nn,no,ne,eo,ni,io,dep,*_=struct.unpack_from("<I11i",h,q)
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
 candidates=[q for q in current if kind(target,q)==s.im[r][2]];assert len(candidates)==1
 return target,candidates[0]
def child(parent,n,want):
 i,r=parent;s=sources[i];refs=s.children[(r,ansi(n))]
 if not refs:return None
 assert len(refs)==1 and kind(i,refs[0])==(ansi("Core"),ansi(want));return i,refs[0]
def sup(r):return resolve(r[0],sources[r[0]].sup[r[1]])
def method(cls,n):
 while cls:
  q=child(cls,n,"Function")
  if q:return q
  cls=sup(cls)
 return None
focus={"MaxPlayers","MaxPlayersAllowed","bUsingArbitration"}|set(sys.argv[4:])
def cdo(r):
 s=sources[r[0]];b=s.payload(r[1]);ref=struct.unpack_from("<i",b,len(b)-4)[0]
 assert ref>0 and s.ex[ref][2]==r[1]
 z=s.payload(ref);p=4;count=collections.Counter();relevant=[]
 def name():
  nonlocal p
  idx,num=struct.unpack_from("<ii",z,p);assert 0<=idx<len(s.names) and num>=0;p+=8;return symbol((s.names[idx],num)),num
 while True:
  offset=p;n,i=name()
  if n=="None":assert i==0;break
  typ,ti=name();size,index=struct.unpack_from("<ii",z,p);p+=8;assert ti==0 and size>=0 and index>=0
  if typ in ("StructProperty","ByteProperty"):name()
  elif typ=="BoolProperty":
   assert size==0 and z[p] in (0,1);value=bool(z[p]);p+=1
   if n in focus:relevant.append((n,typ,index,value,offset))
  elif typ not in ("IntProperty","FloatProperty","ObjectProperty","NameProperty","StrProperty","ArrayProperty","DelegateProperty","InterfaceProperty","ComponentProperty","ClassProperty","StringRefProperty"):raise ValueError("unsupported CDO tag "+typ)
  assert p+size<=len(z)
  if n in focus and typ in ("IntProperty","FloatProperty"):assert size==4;relevant.append((n,typ,index,struct.unpack_from("<i" if typ=="IntProperty" else "<f",z,p)[0],offset))
  if n in focus and typ=="ObjectProperty":
   assert size==4;v=struct.unpack_from("<i",z,p)[0];rr=resolve(r[0],v) if v else None;relevant.append((n,typ,index,qualified(rr) if rr else None,offset))
  p+=size;count[typ]+=1
 assert p==len(z)
 return qualified(r),len(z),dict(sorted(count.items())),relevant,hashlib.sha256(z).hexdigest()
cache={};tagcount=0
for n in ("XComStartupGameInfo","XComMainMenuGame"):
 cls=child((2,0),n,"Class");line=[]
 while cls:line.append(cls);cls=sup(cls)
 baseline={}
 for r in reversed(line):
  if r not in cache:
   cache[r]=cdo(r);tagcount+=sum(cache[r][2].values());print("CDO",cache[r])
  for key,typ,index,val,offset in cache[r][3]:
   assert index==0;baseline[key]=(val,cache[r][0],offset)
 print("lineage",n,[qualified(r) for r in reversed(line)],"explicit baseline",baseline)
 assert baseline["MaxPlayers"][0]==16 and baseline["MaxPlayersAllowed"][0]==32 and "bUsingArbitration" not in baseline
print("qualified distinct CDOs",len(cache),"tags",tagcount)
engine=child((1,0),"GameInfo","Class")
if "BroadcastHandlerClass" in focus:
 for className in ("Actor","Info","GameInfo"):
  r=child((1,0),className,"Class");src=sources[1]
  own=[i for i,(o,n,cl) in src.ex.items() if o==r[1] and kind(1,i) and symbol(kind(1,i)[1]).endswith("Property")]
  print("native class property count",className,len(own))
  if className=="Info":assert not own
 r=child((1,0),"BroadcastHandler","Class");line=[]
 while r:line.append(qualified(r));r=sup(r)
 assert line==["Engine.BroadcastHandler","Engine.Info","Engine.Actor","Core.Object"]
 print("BroadcastHandler ancestry",line)
 for name in ("BroadcastHandlerClass","BroadcastHandler"):
  rr=sources[1].children[(engine[1],ansi(name))];assert len(rr)==1
  b=sources[1].payload(rr[0]);ref=struct.unpack_from("<i",b,len(b)-4)[0]
  assert qualified(resolve(1,ref))=="Engine.BroadcastHandler"
  print("BroadcastHandler property constraint",name,"Engine.BroadcastHandler")
 spawn=method(child((1,0),"Actor","Class"),"Spawn");src=sources[spawn[0]];body=src.payload(spawn[1]);data=struct.unpack_from("<i",body,44)[0];idx=struct.unpack_from("<H",body,48+data)[0]
 assert idx==0
 print("Spawn declared native index",idx)
 init=method(engine,"InitGame");body=src.payload(init[1]);mem,data=struct.unpack_from("<ii",body,40);code=body[48:48+data];at=245
 assert code[at]==0x0f and code[at+1]==1 and qualified(resolve(1,struct.unpack_from("<i",code,at+2)[0]))=="Engine.GameInfo.BroadcastHandler"
 assert code[at+6]==0x1c and qualified(resolve(1,struct.unpack_from("<i",code,at+7)[0]))=="Engine.Actor.Spawn"
 assert code[at+11]==1 and qualified(resolve(1,struct.unpack_from("<i",code,at+12)[0]))=="Engine.GameInfo.BroadcastHandlerClass"
 assert list(code[at+16:at+23])==[0x4a]*7 and code[at+23]==0x16
 print("actual Spawn envelope stored offsets",at,at+24,"one class input/seven empty", "InitGame script SHA256",hashlib.sha256(code).hexdigest())

for n in sorted(focus):
 s=sources[1];r=s.children[(engine[1],ansi(n))];assert len(r)==1
 b=s.payload(r[0]);dim,flags=struct.unpack_from("<iQ",b,16)
 print("property",qualified((1,r[0])),"kind",symbol(kind(1,r[0])[1]),"dim",dim,"flags",hex(flags))
def config(path,logical):
 assert path.is_file() and path.stat().st_size<=4*1024**2
 b=path.read_bytes();section="";results=[]
 for line in b.decode("utf-8-sig").splitlines():
  line=line.strip()
  if line.startswith("[") and line.endswith("]"):section=line[1:-1];continue
  if "=" not in line or line.startswith((";","#")):continue
  k,v=line.split("=",1)
  if (section=="Configuration" and k=="BasedOn") or (section in ("Engine.GameInfo","XComGame.XComGameInfo","XComGame.XComStartupGameInfo","XComGame.XComMainMenuGame","XComGame.XComMainMenuGameInfoNativeBase") and k in focus|{"DefaultGame"}):results.append((section,k,v))
 print("config",logical,"sha",hashlib.sha256(b).hexdigest(),"selected",results)
 return results
base=config(root/"engine"/"config"/"basegame.ini","installed BaseGame.ini")
default=config(root/"xcomgame"/"config"/"defaultgame.ini","installed DefaultGame.ini")
generated=config(generated_config,"isolated generated XComGame.ini")
assert ("Engine.GameInfo","MaxPlayers","16") in base and ("Engine.GameInfo","MaxPlayers","16") in generated
assert ("Engine.GameInfo","DefaultGame","XComGame.XComStartupGameInfo") in default and ("Engine.GameInfo","DefaultGame","XComGame.XComStartupGameInfo") in generated
core=child((0,0),"Object","Class");native={};native_refs={}
s=sources[0]
for r,(outer,n,cl) in s.ex.items():
 if outer!=core[1] or kind(0,r)!=(ansi("Core"),ansi("Function")):continue
 b=s.payload(r)
 if len(b)<63:continue
 data=struct.unpack_from("<i",b,44)[0];tail=48+data
 if data>=0 and tail+15==len(b):
  index=struct.unpack_from("<H",b,tail)[0]
  if index:native.setdefault(index,[]).append(qualified((0,r)));native_refs.setdefault(index,[]).append((0,r))
def formal_layout(r):
 s=sources[r[0]];b=s.payload(r[1]);ref=struct.unpack_from("<i",b,24)[0];fields=[];seen=set()
 while ref:
  assert ref not in seen;seen.add(ref);outer,name,cl=s.ex[ref];body=s.payload(ref);nxt,dim,flags=struct.unpack_from("<iiQ",body,12)
  assert outer==r[1] and dim==1 and len(body)>=28
  fields.append((symbol(name),symbol(kind(r[0],ref)[1]),hex(flags),bool(flags&0x80),bool(flags&0x100),bool(flags&0x400)))
  ref=nxt
 return fields
for index in (122,123,124,126,127,128,146,153,251):
 assert len(native_refs[index])==1
 r=native_refs[index][0];print("native declaration",index,qualified(r),"formal layout",formal_layout(r))
# Native stub parameter references and placeholders are not native code or
# proof of optional argument default values.
for index in (126,127,251):
 r=native_refs[index][0];src=sources[r[0]];b=src.payload(r[1]);memory,data=struct.unpack_from("<ii",b,40);z=b[48:48+data];p=0;mem=0;ops=[];formals=[]
 while p<len(z):
  op=z[p];p+=1;mem+=1;ops.append(op)
  if op in (0x29,0x3a):
   ref=struct.unpack_from("<i",z,p)[0];p+=4;mem+=8;assert ref>0;formals.append(qualified((r[0],ref)))
  elif op not in (0x0b,0x53,0x15,0x25,0x26,0x27,0x28,0x4a):raise ValueError("unqualified native stub")
 assert mem==memory and ops[-1]==0x53
 print("native stub",qualified(r),"stored/memory",p,mem,"Nothing placeholders",ops.count(0x0b),"parameter refs",formals)
for methodname in ("GetIntOption","ParseOption","GrabOption","GetKeyValue"):
 r=method(engine,methodname);assert r
 s=sources[r[0]];b=s.payload(r[1]);memory,data=struct.unpack_from("<ii",b,40);z=b[48:48+data];p=0;mem=0;ops=collections.Counter();calls=[];targets=[];bounds=set();statement_bounds=set();call_shapes=[]
 def read(n,m=None):
  global p,mem
  assert p+n<=len(z);v=z[p:p+n];p+=n;mem+=n if m is None else m;return v
 def ref():
  i=struct.unpack("<i",read(4,8))[0]
  if i>0:return qualified((r[0],i))
  if i<0:return ".".join(symbol(k) for k in import_path(s.im,i))
  return "None"
 def fname():
  i,num=struct.unpack("<ii",read(8));assert 0<=i<len(s.names);return symbol((s.names[i],num))
 def args(depth):
  count=0;empty=0
  while z[p]!=0x16:
   empty+=int(z[p]==0x4a);count+=1;expr(depth+1)
  bounds.add(mem);read(1);ops[0x16]+=1;return count,empty
 def expr(depth=0):
  global p,mem
  assert depth<=24;bounds.add(mem)
  if depth==0:statement_bounds.add(mem)
  op=read(1)[0];ops[op]+=1
  if op in (0,1,2,3,0x20,0x48,0x3a):ref()
  elif op in (4,0x2d,0x51):expr(depth+1)
  elif op==0x0f:expr(depth+1);expr(depth+1)
  elif op in (6,7):
   target=struct.unpack("<H",read(2))[0];targets.append(target)
   if op==7:expr(depth+1)
  elif op==0x1c:
   target=ref();calls.append(target);shape=args(depth);call_shapes.append((target,shape))
  elif op in (0x1b,0x37):
   target=fname();calls.append(target);shape=args(depth);call_shapes.append((target,shape))
  elif op==0x21:fname()
  elif op==0x1f:
   end=z.index(0,p);read(end-p+1)
  elif op==0x1d:read(4)
  elif op in (0x24,0x2c):read(1)
  elif op==0x38:cast=read(1)[0];calls.append("primitive cast "+hex(cast));expr(depth+1)
  elif op in (8,11,0x17,0x25,0x26,0x27,0x28,0x2a,0x53,0x4a):pass
  elif op>=0x60:
   index=op if op>=0x70 else ((op-0x60)<<8)|read(1)[0];assert len(native.get(index,[]))==1;target="native "+str(index)+":"+native[index][0];calls.append(target);shape=args(depth);call_shapes.append((target,shape))
  else:raise ValueError("unsupported opcode "+hex(op))
 while p<len(z):expr()
 assert p==data and mem==memory and all(t in bounds and t in statement_bounds for t in targets)
 print("option method",qualified(r),"stored/memory",p,mem,"branches",len(targets),"tokens",sum(ops.values()),"statements",len(statement_bounds),"targets",targets,"token kinds",len(ops),"sha",hashlib.sha256(z).hexdigest(),"symbolic calls",calls,"formal layout",formal_layout(r),"call args/empty counts",call_shapes)
for s in sources:s.f.close()
print("PASS inspection-only actual baseline/config and option envelope; no runtime values inferred")
