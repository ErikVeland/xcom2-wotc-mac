#!/usr/bin/env python3
"""Independent actual stationary instance-transform scene oracle."""
from inspect_component_preload import ComponentOracle
from inspect_world_graph import Map,expected,read_name,ansi
from inspect_static_mesh import StaticMeshOracle
import hashlib,struct,math,pathlib,subprocess,sys
def tags(b,p,names):
 def name():
  nonlocal p
  i,j=struct.unpack_from("<ii",b,p);p+=8;assert 0<=i<len(names) and j>=0;return names[i][1:].decode("ascii"),j
 while True:
  f,num=name()
  if f=="None":return
  kind,_=name();n,i=struct.unpack_from("<ii",b,p);p+=8
  if kind in ("StructProperty","ByteProperty"):name()
  if kind=="BoolProperty":n=1
  assert p+n<=len(b);yield f,kind,b[p:p+n];p+=n
def state():return {"location":(0.,0.,0.),"pivot":(0.,0.,0.),"rotation":(0,0,0),"scale":1.,"vector":(1.,1.,1.),"hidden":False,"based":False,"absolute":False,"haveLocation":False}
def apply(t,rows,actor):
 for f,k,v in rows:
  if f==("Location" if actor else "Translation"):t["location"]=struct.unpack("<3f",v);t["haveLocation"]=True
  elif f=="Rotation":t["rotation"]=struct.unpack("<3i",v)
  elif f==("DrawScale" if actor else "Scale"):t["scale"]=struct.unpack("<f",v)[0]
  elif f==("DrawScale3D" if actor else "Scale3D"):t["vector"]=struct.unpack("<3f",v)
  elif actor and f=="PrePivot":t["pivot"]=struct.unpack("<3f",v)
  elif f==("bHidden" if actor else "HiddenGame"):t["hidden"]=bool(v[0])
  elif actor and f=="Base":t["based"]=struct.unpack("<i",v)[0]!=0
  elif not actor and f in ("AbsoluteTranslation","AbsoluteRotation","AbsoluteScale","bAbsoluteTranslation","bAbsoluteRotation","bAbsoluteScale"):t["absolute"]|=bool(v[0])
def matrix(t):
 def sin(a):return math.sin(float(((a>>2)&0x3fff)*math.tau/16384))
 p,y,r=t["rotation"];sp,sy,sr=map(sin,(p,y,r));cp,cy,cr=map(lambda v:sin(v+16384),(p,y,r))
 s,ss,sz=[v*t["scale"] for v in t["vector"]]
 m=[cp*cy*s,cp*sy*s,sp*s,0.,(sr*sp*cy-cr*sy)*ss,(sr*sp*sy+cr*cy)*ss,-sr*cp*ss,0.,-(cr*sp*cy+sr*sy)*sz,(sr*cy-cr*sp*sy)*sz,cr*cp*sz,0.,0.,0.,0.,1.]
 for k in range(3):m[12+k]=t["location"][k]-sum(t["pivot"][j]*m[4*j+k] for j in range(3))
 return m
def product(a,b):return [sum(a[4*i+k]*b[4*k+j] for k in range(4)) for i in range(4) for j in range(4)]
class SceneOracle(StaticMeshOracle):
 def witness(self,m):
  refs={};meshes={}
  for row in super().witness(m):
   q=row.split()
   if q[0]=="L":refs[int(q[1])]=int(q[2])
   if q[0]=="M":
    r,at,n=int(q[1]),int(q[3]),int(q[4]);raw=m.read(*m.extents[r]);meshes[r]=list(struct.iter_unpack("<3f",raw[at+16:at+16+12*n]))
  h=m.read(0,m.header);_,q=read_name(h,12);_,nn,no,ne,eo,ni,io,dep,*_=struct.unpack_from("<I11i",h,q);p=eo;arch={}
  for r in range(1,ne+1):
   arch[r]=struct.unpack_from("<i",h,p+20)[0];net=struct.unpack_from("<i",h,p+44)[0];p+=68+net*4
  def defaults(cls,actor):
   t=state()
   for c in reversed(self.chain(cls)):
    s=self.sources[c[0]];cd=struct.unpack_from("<i",self.payload(c),len(self.payload(c))-4)[0]
    apply(t,tags(self.payload((c[0],cd)),4,s.names),actor)
   return t
  out=[];skipped=0;coords=[]
  for comp,mesh in sorted(refs.items()):
   actor=m.ex[comp][0];cl,cdo=self.mapcls(m,m.ex[actor][2]);name=self.name(cl)
   if name not in ("Engine.StaticMeshActor","XComGame.XComLevelActor") or arch[actor] or arch[comp]>=0:skipped+=1;continue
   cc,cd=self.mapcls(m,m.ex[comp][2]);assert self.name(cc)=="Engine.StaticMeshComponent"
   t=defaults(cl,True);c=defaults(cc,False)
   templates=[]
   if name=="XComGame.XComLevelActor":templates.append(self.cls("Engine","StaticMeshActor"))
   templates.append((cl,cdo))
   for cls,default in templates:
    s=self.sources[cls[0]];rs=s.children[(default,ansi("StaticMeshComponent0"))];assert len(rs)==1
    apply(c,tags(self.payload((cls[0],rs[0])),16,s.names),False)
   apply(t,tags(m.read(*m.extents[actor]),26,m.names),True)
   apply(c,tags(m.read(*m.extents[comp]),8,m.names),False)
   if not t["haveLocation"] or t["hidden"] or t["based"] or c["hidden"] or c["absolute"]:skipped+=1;continue
   world=product(matrix(c),matrix(t));out.append([actor,comp,mesh,*t["location"],*t["rotation"],t["scale"],*t["vector"],*world])
   for v in meshes[mesh]:coords.append([sum(v[k]*world[4*k+j] for k in range(3))+world[12+j] for j in range(3)])
  assert out and coords
  return out,[len(out),skipped,*[min(v[k] for v in coords) for k in range(3)],*[max(v[k] for v in coords) for k in range(3)]]
 def verify(self,m,probe,outfile=None):
  expected,bounds=self.witness(m);observed=[];sources=[*self.sources,m];stats=[]
  args=[str(probe),*[str(s.path) for s in sources]]+([str(outfile)] if outfile else [])
  pr=subprocess.Popen(args,stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
  try:
   while True:
    line=pr.stdout.readline().decode().strip()
    if not line:raise ValueError(pr.stderr.read().decode())
    if line.startswith("D "):
     i,flag,lo,po,u,c=map(int,line.split()[1:]);src=sources[i];assert flag==(8 if i==3 else 65536) and (lo,po,u,c) in src.rows
     data=pr.stdout.read(c);src.f.seek(po);assert data==src.f.read(c)
     pr.stdin.write(b"OK\n"+src.read(lo,u));pr.stdin.flush();continue
    if line.startswith("I "):observed.append([float(v) for v in line.split()[1:]])
    elif line.startswith("R "):actual=[float(v) for v in line.split()[1:]]
    elif line.startswith("G "):stats.append(line)
    elif line=="P":break
    else:raise ValueError(f"unexpected row {line}")
   pr.stdin.close();assert pr.wait(timeout=15)==0
   assert len(observed)==len(expected)
   def compare(a,b):
    assert len(a)==len(b)
    for j,(x,y) in enumerate(zip(a,b)):assert math.isclose(x,y,rel_tol=1e-6,abs_tol=.001),(j,x,y)
   for a,b in zip(observed,expected):compare(a,b)
   compare(actual,bounds)
   print(m.path.stem,"PASS actual stationary instances",int(actual[0]),"withheld",int(actual[1]),"world AABB",*[round(x,3) for x in actual[2:]])
   if stats:print(*stats,sep="\n")
  finally:
   if pr.poll() is None:pr.kill();pr.wait()
if __name__=="__main__":
 root,decoder,probe=map(pathlib.Path,sys.argv[1:4]);g=SceneOracle(root,decoder)
 for key in expected:g.verify(Map(root/(key+".upk"),decoder),probe,pathlib.Path(sys.argv[4])/(key+"-static-diagnostic.png") if len(sys.argv)>4 else None)
