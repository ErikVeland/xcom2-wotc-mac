#!/usr/bin/env python3
"""Independent actual material override/Diffuse parameter/TFC mip oracle."""
from inspect_static_scene import SceneOracle,tags
from inspect_static_mesh import StaticMeshOracle
from inspect_component_preload import ComponentOracle,fingerprint
from inspect_world_graph import Map,expected,nm,profile
import hashlib,struct,pathlib,subprocess,sys
class DiffuseOracle(SceneOracle):
 def witness(self,m):
  scene,_=super().witness(m);meshes={};materialOverrides={};component=0;mesh=0
  for row in ComponentOracle.witness(self,m):
   q=row.split()
   if q[0]=="C":component=int(q[1])
   if q[:2]==["V","Materials"]:materialOverrides[component]=[int(x) for x in q[9:]]
  for row in StaticMeshOracle.witness(self,m):
   q=row.split()
   if q[0]=="M":mesh=int(q[1]);meshes[mesh]=[]
   if q[0]=="S":meshes[mesh].append(int(q[1]))
  def kind(r):
   if r>0:return self.mapclass_identity(m,m.ex[r][2])[1]
   return nm(m.im[r][2][1])
  def material(r):
   original=r;parent=0;seen=set()
   while r>0 and kind(r)=="MaterialInstanceConstant":
    assert r not in seen;seen.add(r);base=0;chosen=None
    for f,k,v in tags(m.read(*m.extents[r]),4,m.names):
     if f=="Parent":base=struct.unpack("<i",v)[0]
     elif f=="TextureParameterValues":
      count=struct.unpack_from("<I",v)[0];p=4;names=set()
      for _ in range(count):
       name=None;value=0
       for f,k,w in tags(v,p,m.names):
        if f=="ParameterName":i,j=struct.unpack("<ii",w);assert j==0;name=m.names[i][1:].decode()
        elif f=="ParameterValue":value=struct.unpack("<i",w)[0]
        else:assert f=="ExpressionGUID" and len(w)==16
        p+=24+len(w)+(8 if k in ("StructProperty","ByteProperty") else 0)
       p+=8;assert name and name not in names;names.add(name)
       if name=="Diffuse":chosen=value
      assert p==len(v)
    if r==original:parent=base
    if chosen:return r,chosen if kind(chosen)=="Texture2D" else 0,parent
    r=base
   return 0,0,parent
  rows=[];textures={}
  if m.path.stem=="xpack_shell_intro":rows.append(self.camera(m))
  for actor,comp,mesh,*rest in scene:
   override=materialOverrides.get(comp,[])
   for j,r in enumerate(meshes[mesh]):
    materialRef=override[j] if j<len(override) and override[j] else r
    d,t,p=material(materialRef);rows.append(f"L {comp} {j} {materialRef} {d} {t} {p}")
    if t>0 and t not in textures:textures[t]=self.mip(m,t)
  for t,v in sorted(textures.items()):rows.append(v[0])
  return rows+["N unqualified texture bulk refused","N unqualified cache identity refused"],textures
 def camera(self,m):
  def payload(r):return m.read(*m.extents[r])
  def subarray(v):
   n=struct.unpack_from("<I",v)[0];p=4;out=[]
   for _ in range(n):
    row=[]
    for f,k,w in tags(v,p,m.names):
     row.append((f,k,w));p+=24+len(w)+(8 if k in ("StructProperty","ByteProperty") else 0)
    p+=8;out.append(row)
   assert p==len(v);return out
  def fn(v):return struct.unpack("<f",v)[0]
  def name(v):i,j=struct.unpack("<ii",v);assert j==0;return m.names[i][1:].decode()
  def refs(v):return struct.unpack("<"+"i"*(len(v)//4),v)[1:]
  timeline=2771;director=2802;group=2783;move=2820;fov=2807;action=8094;actor=2465
  assert m.ex[m.ex[director][0]][0]==timeline and m.ex[group][0]==timeline and m.ex[move][0]==group and m.ex[fov][0]==group
  cut=next(subarray(v)[0] for f,k,v in tags(payload(director),4,m.names) if f=="CutTrack");cut=dict((f,v) for f,k,v in cut);cutTime=fn(cut["Time"]);target=name(cut["TargetCamGroup"]);assert target=="Cam1"
  assert target==next(name(v) for f,k,v in tags(payload(group),4,m.names) if f=="GroupName")
  transforms={}
  for f,k,v in tags(payload(move),4,m.names):
   if f not in ("PosTrack","EulerTrack"):continue
   points=next(subarray(w) for ff,kk,w in tags(v,0,m.names) if ff=="Points");assert len(points)==1
   key=dict((f,v) for f,k,v in points[0]);transforms[f]=(fn(key["InVal"]),struct.unpack("<3f",key["OutVal"]))
  t,pos=transforms["PosTrack"];et,euler=transforms["EulerTrack"];assert t==et
  fovKey=next(subarray(w)[0] for f,k,v in tags(payload(fov),4,m.names) if f=="FloatTrack" for ff,kk,w in tags(v,0,m.names) if ff=="Points")
  angle=next(fn(v) for f,k,v in fovKey if f=="OutVal")
  links=next(subarray(v) for f,k,v in tags(payload(action),4,m.names) if f=="VariableLinks")
  mapping={}
  for link in links:
   label=next(v[4:-1].decode() for f,k,v in link if f=="LinkDesc");mapping[label]=next(refs(v) for f,k,v in link if f=="LinkedVariables")
  assert mapping["Data"]==(timeline,) and mapping["Cam1"]==(8122,)
  assert next(struct.unpack("<i",v)[0] for f,k,v in tags(payload(8122),4,m.names) if f=="ObjValue")==actor
  cl,cd=self.cls("Engine","CameraActor");aspect=next(fn(v) for f,k,v in tags(self.payload((cl[0],cd)),4,self.sources[cl[0]].names) if f=="AspectRatio")
  f32=lambda x:struct.unpack("<f",struct.pack("<f",x))[0]
  rot=[int(f32(euler[i]*f32(182.04444885253906))) for i in (1,2,0)]
  return "A "+" ".join(map(str,(timeline,action,director,group,move,fov,actor)))+" "+" ".join(format(x,".9g") for x in (t,cutTime,angle,aspect,*pos,*euler))+" "+" ".join(map(str,rot))
 def mip(self,m,r):
  off,n=m.extents[r];b=m.read(off,n);p=4;attrs={"SRGB":1}
  for f,k,v in tags(b,4,m.names):
   if f in ("Format","TextureFileCacheName"):
    i,j=struct.unpack("<ii",v);assert j==0;attrs[f]=m.names[i][1:].decode()
   elif f in ("SizeX","SizeY"):attrs[f]=struct.unpack("<I",v)[0]
   elif f=="SRGB":attrs[f]=v[0]
   p+=24+len(v)+(8 if k in ("StructProperty","ByteProperty") else 0)
  p+=8
  assert struct.unpack_from("<4I",b,p)==(0,0,0,off+p+16);p+=16
  count=struct.unpack_from("<I",b,p)[0];p+=4;fmt=attrs["Format"];cache=attrs["TextureFileCacheName"]
  for i in range(count):
   flags,raw,packed,offset=struct.unpack_from("<4I",b,p);p+=16;inline=None
   if flags==0:assert raw==packed and offset==off+p;inline=b[p:p+packed];p+=packed
   elif flags==33:assert (raw,packed,offset)==(0,0xffffffff,0xffffffff)
   else:assert flags==257
   w,h=struct.unpack_from("<2I",b,p);p+=8
   assert w==max(4,attrs["SizeX"]>>i) and h==max(4,attrs["SizeY"]>>i)
   if flags==33 or max(w,h)>1024:continue
   assert raw==((w+3)//4)*((h+3)//4)*(8 if fmt=="PF_DXT1" else 16)
   if flags:
    path=m.path.parent/(cache.lower()+".tfc")
    with path.open("rb") as file:
     file.seek(offset);window=file.read(packed)
    magic,bs,cp,cu,pn,rn=struct.unpack_from("<6I",window);assert (magic,bs,cu,pn,rn)==(0x9e2a83c1,2097152,raw,len(window)-24,raw) and cp==pn
    data=window[24:];result=subprocess.run(["/usr/bin/sandbox-exec","-p",profile,str(m.decoder),str(raw)],input=data,capture_output=True,check=True,timeout=8).stdout;assert len(result)==raw
    request=(path.name,offset+24,len(data),raw)
   else:result=inline;request=None;data=None
   return f"Q {r} {fmt} {cache} {i} {flags} {w} {h} {raw} {packed} {offset} {attrs['SRGB']} {fingerprint(result)}",request,data,result
  raise ValueError("no qualified diffuse mip")
 def verify(self,m,probe,outfile=None):
  wanted,textures=self.witness(m);observed=[];sources=[*self.sources,m];requests={v[1]:(v[2],v[3]) for v in textures.values() if v[1]};seen=set();stats=[]
  args=[str(probe),*[str(s.path) for s in sources],str(m.path.parent)]+([str(outfile)] if outfile else [])
  pr=subprocess.Popen(args,stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
  try:
   while True:
    line=pr.stdout.readline().decode().strip()
    if not line:raise ValueError(pr.stderr.read().decode())
    if line.startswith("D "):
     i,flag,lo,po,u,c=map(int,line.split()[1:]);src=sources[i];assert flag==(8 if i==3 else 65536) and (lo,po,u,c) in src.rows
     data=pr.stdout.read(c);src.f.seek(po);assert data==src.f.read(c)
     pr.stdin.write(b"OK\n"+src.read(lo,u));pr.stdin.flush();continue
    if line.startswith("T "):
     _,name,off,packed,raw=line.split();key=(name,int(off),int(packed),int(raw));assert key in requests
     data=pr.stdout.read(key[2]);assert data==requests[key][0];seen.add(key)
     pr.stdin.write(b"OK\n"+requests[key][1]);pr.stdin.flush();continue
    if line.startswith("G "):stats.append(line);continue
    if line=="P":break
    observed.append(line)
   pr.stdin.close();assert pr.wait(timeout=20)==0
   assert seen==set(requests)
   if observed!=wanted:
    for a,b in zip(observed,wanted):
     if a!=b:raise ValueError((a,b))
    raise ValueError("row length mismatch")
   links=[x.split() for x in observed if x.startswith("L ")]
   print(m.path.stem,"PASS actual material sections",len(links),"local diffuse bindings",sum(int(r[5])>0 for r in links),"decoded exact local BC texture resources",len(textures),"decoded source BC bytes",sum(len(v[3]) for v in textures.values()))
   print("actual diffuse witness SHA256",hashlib.sha256("\n".join(observed).encode()).hexdigest())
   if stats:print(*stats,sep="\n")
  finally:
   if pr.poll() is None:pr.kill();pr.wait()
if __name__=="__main__":
 root,decoder,probe=map(pathlib.Path,sys.argv[1:4]);g=DiffuseOracle(root,decoder)
 for key in expected:g.verify(Map(root/(key+".upk"),decoder),probe,pathlib.Path(sys.argv[4])/(key+"-diffuse-diagnostic.png") if len(sys.argv)>4 else None)
