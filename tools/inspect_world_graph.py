#!/usr/bin/env python3
"""Independent strict actor/archetype/property witness against installed
map/class packages, compared to a native original C++ bounded reader."""
import collections,hashlib,pathlib,struct,subprocess,sys
from inspect_world_map import Map,expected,nm,profile
from qualify_cross_package import metadata,read_name,import_path,ansi,CLASS
from qualify_wotc_metadata import EXPECTED
class Outer:
 def __init__(self,path,decoder):
  self.path=path;self.decoder=decoder;self.f=path.open("rb")
  assert hashlib.file_digest(path.open("rb"),"sha256").hexdigest()==EXPECTED[path.stem][0]
  tag,bs,packed,raw=struct.unpack("<4I",self.f.read(16));assert tag==0x9e2a83c1 and bs==2097152
  table=list(struct.iter_unpack("<II",self.f.read(8*((raw+bs-1)//bs))))
  self.rows=[];po=self.f.tell();lo=0
  for c,u in table:self.rows.append((lo,po,u,c));lo+=u;po+=c
  assert po==path.stat().st_size and lo==raw and sum(c for c,u in table)==packed
  self.cache=collections.OrderedDict();self.raw=raw
  header=struct.unpack_from("<I",self.read(0,12),8)[0];h=self.read(0,header);self.im,self.ex=metadata(h)
  _,q=read_name(h,12);_,nn,no,ne,eo,ni,io,dep,*_=struct.unpack_from("<I11i",h,q)
  self.names=[];p=no
  for _ in range(nn):
   n,p=read_name(h,p);self.names.append(n);p+=8
  self.sup={};self.extents={};self.children=collections.defaultdict(list);p=eo
  for r in range(1,ne+1):
   self.sup[r]=struct.unpack_from("<i",h,p+4)[0];size,off,flags,net=struct.unpack_from("<4i",h,p+32);self.extents[r]=(off,size);p+=68+4*net
   o,n,c=self.ex[r];self.children[o,n].append(r)
  assert p==dep
 def read(self,off,n):
  assert 0<=off<=self.raw-n and n<=16*1024*1024;out=bytearray()
  for i,(lo,po,u,c) in enumerate(self.rows):
   if not n:break
   if not lo<=off<lo+u:continue
   if i not in self.cache:
    self.f.seek(po);data=self.f.read(c);assert len(data)==c
    r=subprocess.run(["/usr/bin/sandbox-exec","-p",profile,str(self.decoder),str(u)],input=data,capture_output=True,check=True,timeout=8)
    assert len(r.stdout)==u;self.cache[i]=r.stdout
    if len(self.cache)>8:self.cache.popitem(last=False)
   self.cache.move_to_end(i);take=min(n,lo+u-off);out.extend(self.cache[i][off-lo:off-lo+take]);off+=take;n-=take
  assert not n;return bytes(out)
 def payload(self,r):return self.read(*self.extents[r])
class Graph:
 def __init__(self,root,decoder):
  self.aliases=("Core","Engine","XComGame");self.sources=[Outer(root/(n.lower()+".upk"),decoder) for n in self.aliases];self.lineage={};self.fields={};self.payloads={}
 def payload(self,r):
  if r not in self.payloads:self.payloads[r]=self.sources[r[0]].payload(r[1])
  return self.payloads[r]
 def name(self,r):
  i,ref=r;s=self.sources[i];names=[]
  while ref:
   o,n,c=s.ex[ref];names.append(nm(n));ref=o
  return self.aliases[i]+"."+".".join(reversed(names))
 def cls(self,pkg,n):
  i=self.aliases.index(pkg);s=self.sources[i];rr=s.children[(0,ansi(n))];assert len(rr)==1
  r=(i,rr[0]);body=self.payload(r);assert s.ex[r[1]][2]==0
  default=struct.unpack_from("<i",body,len(body)-4)[0];assert default>0 and s.ex[default][2]==r[1] and nm(s.ex[default][1])=="Default__"+n
  return r,default
 def resolve(self,i,r):
  if r>0:return i,r
  if r==0:return None
  s=self.sources[i];p=import_path(s.im,r);assert p and len(p)==2
  return self.cls(nm(p[0]),nm(p[1]))[0]
 def chain(self,r):
  if r not in self.lineage:
   line=[];seen=set();k=r
   while k:
    assert k not in seen and len(line)<64;seen.add(k);line.append(k);s=self.sources[k[0]];k=self.resolve(k[0],s.sup[k[1]])
   assert self.name(line[-1])=="Core.Object";self.lineage[r]=line
  return self.lineage[r]
 def mapclass_identity(self,m,ref):
  assert ref<0;o,n,sig=m.im[ref];assert sig==CLASS and o!=0
  if o<0:
   root,p,kind=m.im[o];assert root==0 and tuple(nm(x) for x in kind)==("Core","Package")
  else:
   root,p,kind=m.ex[o];assert root==0 and m.class_name(o)=="Core.Package"
  return nm(p),nm(n)
 def mapcls(self,m,ref):return self.cls(*self.mapclass_identity(m,ref))
 def field(self,cls,name,typ,num,index):
  key=(cls,name,typ,num)
  if key not in self.fields:
   found=None
   for owner in self.chain(cls):
    src=self.sources[owner[0]];rr=src.children[(owner[1],(b"\x01"+name.encode(),num))]
    if rr:
     assert len(rr)==1;r=(owner[0],rr[0]);cl=src.ex[r[1]][2]
     assert cl<0
     decl=nm(src.im[cl][1]);assert decl==typ or typ=="ObjectProperty" and decl=="ComponentProperty",(name,typ,decl)
     found=(r,decl);break
   assert found;self.fields[key]=found
  r,decl=self.fields[key];body=self.payload(r);assert index<struct.unpack_from("<I",body,16)[0]
  return r,decl,body
 def witness(self,m):
  roots=m.witness();parts=next(r for r in roots if r.startswith("R ")).split();level=int(parts[2])
  refs=[int(r.split()[1]) for r in roots if r.startswith("A ") and int(r.split()[1])]
  # Need archetype references from exact actual header export table.
  h=m.read(0,m.header);_,q=read_name(h,12);_,nn,no,ne,eo,ni,io,dep,*_=struct.unpack_from("<I11i",h,q);p=eo;arch={}
  for r in range(1,ne+1):
   arch[r]=struct.unpack_from("<i",h,p+20)[0];net=struct.unpack_from("<i",h,p+44)[0];p+=68+net*4
  rows={}
  for actor in sorted(refs,key=lambda r:m.extents[r][0]):
   cl=m.ex[actor][2];cls,cdo=self.mapcls(m,cl);line=self.chain(cls);assert any(self.name(c)=="Engine.Actor" for c in line)
   ar=arch[actor];seen=set();r=ar
   while r:
    assert r>0 and m.ex[r][2]==cl and r not in seen and len(seen)<32;seen.add(r);r=arch[r]
   off,size=m.extents[actor];b=m.read(off,size);assert struct.unpack_from("<ii",b)==(cl,cl);p=26;stats=collections.Counter();links=[]
   def name():
    nonlocal p
    i,n=struct.unpack_from("<ii",b,p);p+=8;assert 0<=i<len(m.names) and n>=0;return m.names[i][1:].decode("ascii"),n
   while True:
    field,num=name()
    if field=="None":assert num==0 and p==len(b);break
    typ,k=name();assert k==0;size,index=struct.unpack_from("<ii",b,p);p+=8;assert 0<=size<=len(b)-p and index>=0
    extra=name() if typ in ("StructProperty","ByteProperty") else None
    prop,decl,db=self.field(cls,field,typ,num,index);stats["tags"]+=1
    if typ=="BoolProperty":assert size==0 and b[p] in (0,1);p+=1
    if typ=="ObjectProperty":
     assert size==4;ref=struct.unpack_from("<i",b,p)[0]
     if decl=="ComponentProperty":assert ref>0;stats["components"]+=1
     if ref>0:
      stats["owned" if m.ex[ref][0]==actor else "other"]+=1
      assert len(db)==(54 if struct.unpack_from("<Q",db,20)[0]&0x20 else 52)
      expectedRef=struct.unpack_from("<i",db,len(db)-4)[0];actual=self.mapclass_identity(m,m.ex[ref][2])
      if actual==("Engine","Model"):
       assert field=="Brush" and decl=="ObjectProperty" and expectedRef<0 and tuple(nm(n) for n in import_path(self.sources[prop[0]].im,expectedRef))==actual
       links.append(f"O {ref} Engine.Model[native-only]")
      else:
       target,_=self.mapcls(m,m.ex[ref][2]);wanted=self.resolve(prop[0],expectedRef);assert wanted in self.chain(target)
       links.append(f"O {ref} {self.name(target)}")
     elif ref<0:assert ref in m.im;stats["negative"]+=1
     else:stats["zero"]+=1
    if field in ("Location","Rotation") and typ=="StructProperty":
     assert size==12 and extra==("Vector" if field=="Location" else "Rotator",0);stats[field.lower()]+=1
    p+=size
   row=f"A {actor} {self.name(cls)} {cdo} {len(line)} {ar} {len(seen)} "+" ".join(str(stats[k]) for k in ("tags","components","owned","other","negative","zero","location","rotation"))
   rows[actor]=[row,*links]
  brush,bcdo=self.cls("Engine","Brush");comp,ccdo=self.cls("Engine","BrushComponent");broadcast,dcdo=self.cls("Engine","BroadcastHandler")
  z=self.payload((1,bcdo));p=4;rs={}
  def cdo_name():
   nonlocal p
   i,j=struct.unpack_from("<ii",z,p);p+=8;return self.sources[1].names[i][1:].decode("ascii")
  while True:
   f=cdo_name()
   if f=="None":break
   t=cdo_name();size,index=struct.unpack_from("<ii",z,p);p+=8
   if t in ("StructProperty","ByteProperty"):cdo_name()
   elif t=="BoolProperty":p+=1
   if f in ("BrushComponent","CollisionComponent"):assert t=="ObjectProperty" and size==4;rs[f]=struct.unpack_from("<i",z,p)[0]
   elif f=="Components":assert t=="ArrayProperty" and size==8;count,r=struct.unpack_from("<ii",z,p);assert count==1;rs[f]=r
   else:assert f!="Brush"
   p+=size
  assert p==len(z) and len(rs)==3 and len(set(rs.values()))==1
  component=next(iter(rs.values()));assert self.sources[1].ex[component][0]==bcdo and self.sources[1].ex[component][2]==comp[1]
  return [f"B {brush[1]} {bcdo} {comp[1]} {ccdo} {component} {broadcast[1]} {dcdo}"]+[x for r in sorted(rows) for x in rows[r]]+["N invalid transient actor class refused","P"]
 def verify(self,m,probe):
  expected=self.witness(m);observed=[];sources=[*self.sources,m]
  pr=subprocess.Popen([str(probe),*[str(s.path) for s in sources]],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
  try:
   while True:
    line=pr.stdout.readline().decode().strip()
    if not line:raise ValueError(pr.stderr.read().decode())
    if line.startswith("D "):
     i,flag,lo,po,u,c=map(int,line.split()[1:]);src=sources[i];assert flag==(8 if i==3 else 65536) and (lo,po,u,c) in src.rows
     data=pr.stdout.read(c);src.f.seek(po);assert data==src.f.read(c)
     pr.stdin.write(b"OK\n"+src.read(lo,u));pr.stdin.flush();continue
    observed.append(line)
    if line=="P":break
   pr.stdin.close();assert pr.wait(timeout=10)==0
   assert observed==expected
   print(m.path.stem,"PASS",sum(r.startswith("A ") for r in observed),"exact actor class/archetype/tag graph bindings",sum(r.startswith("O ") for r in observed),"direct local object links")
   a=[r.split() for r in observed if r.startswith("A ")]
   aggregate=[sum(int(r[i]) for r in a) for i in range(7,15)]
   nativeOnly=sum(r.endswith("[native-only]") for r in observed)
   assert aggregate==({"xcomshell":[1494,440,440,20,1,1,210,177],"xpack_shell_intro":[1884,506,506,32,1,1,232,186]}[m.path.stem])
   assert nativeOnly==(2 if m.path.stem=="xcomshell" else 3)
   print("tags, component tags, owned/other/negative/null refs, location/rotation",*aggregate,"native-only Model",nativeOnly)
   print("world graph SHA256",hashlib.sha256("\n".join(observed).encode()).hexdigest())
  finally:
   if pr.poll() is None:pr.kill();pr.wait()
if __name__=="__main__":
 root,decoder,probe,binary=map(pathlib.Path,sys.argv[1:5]);subprocess.run([sys.executable,str(pathlib.Path(__file__).with_name("qualify_constructor_defaults.py")),str(binary)],check=True,stdout=subprocess.DEVNULL);g=Graph(root,decoder)
 for name in expected:g.verify(Map(root/(name+".upk"),decoder),probe)
