#!/usr/bin/env python3
"""Independent cooked material graph and stripped-node witness."""
from inspect_diffuse_resources import *
class MaterialGraphOracle(DiffuseOracle):
 def witness(self,m):
  links,_=super().witness(m);masters=set();visited=set()
  for line in links:
   if not line.startswith("L "):continue
   r=int(line.split()[3])
   while r>0 and r not in visited:
    visited.add(r);cl=self.mapclass_identity(m,m.ex[r][2])[1]
    if cl=="Material":masters.add(r);break
    assert cl=="MaterialInstanceConstant"
    r=next(struct.unpack("<i",v)[0] for f,k,v in tags(m.read(*m.extents[r]),4,m.names) if f=="Parent")
    assert r
  rows=[]
  fields=set("DiffuseColor DiffusePower SpecularColor Roughness Cavity Normal EmissiveColor Opacity OpacityMask Distortion CustomLighting TwoSidedLightingMask WorldPositionOffset".split())
  for r in sorted(masters):
   b=m.read(*m.extents[r]);p=4;outputs=[];slots=None
   for f,k,v in tags(b,4,m.names):
    if f=="Expressions":
     slots=struct.unpack("<"+"i"*(len(v)//4),v);assert slots[0]==len(slots)-1;slots=slots[1:]
    if f in fields:
     t=dict((a,struct.unpack("<i",w)[0]) for a,z,w in tags(v,0,m.names) if a in ("Expression","OutputIndex"))
     outputs.append(f"O {f} {int('Expression' in t)} {t.get('Expression',0)} {int('OutputIndex' in t)} {t.get('OutputIndex',0)}")
    p+=24+len(v)+(8 if k in ("StructProperty","ByteProperty") else 0)
   p+=8;assert slots is not None
   live=[x for x in slots if x];assert len(set(live))==len(live)
   rows.append(f"M {r} {len(slots)} {len(live)} {len(b)-p} {fingerprint(b[p:])}")
   rows.extend(outputs)
   for x in live:
    assert m.ex[x][0]==r
    kind=self.mapclass_identity(m,m.ex[x][2])[1];d=m.read(*m.extents[x]);param="-";owner=0;at=4
    for f,k,v in tags(d,4,m.names):
     if f=="ParameterName":i,n=struct.unpack("<ii",v);assert n==0;param=m.names[i][1:].decode()
     if f=="Material":owner=struct.unpack("<i",v)[0]
     at+=24+len(v)+(8 if k in ("StructProperty","ByteProperty") else 0)
    assert owner==r and at+8==len(d)
    rows.append(f"E {x} {kind} {param} {fingerprint(d)}")
  def path(r):
   if not r:return ""
   o,n,c=(m.im if r<0 else m.ex)[r]
   return path(o)+"/"+nm(n)+(f"#{n[1]}" if n[1] else "")
  sk=set()
  for row in ComponentOracle.witness(self,m):
   q=row.split()
   if q[0]=="C":component=int(q[1])
   if q[0]!="V" or q[1] not in ("SkeletalMesh","PhysicsAsset","AnimTreeTemplate","AnimSets"):continue
   for target in map(int,q[9:]):
    if not target:continue
    rows.append(f"R {component} {q[1]} {target} {path(target)}")
    if q[1]=="SkeletalMesh" and target>0:
     assert self.mapclass_identity(m,m.ex[target][2])[1]=="SkeletalMesh";sk.add(target)
  for r in sorted(sk):
   b=m.read(*m.extents[r]);rows.append(f"K {r} {len(b)} {fingerprint(b)}")
  return rows,{}
 def verify(self,m,probe):
  wanted,_=self.witness(m);observed=[];sources=[*self.sources,m]
  args=[str(probe),*[str(s.path) for s in sources],str(m.path.parent)]
  pr=subprocess.Popen(args,stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
  try:
   while True:
    line=pr.stdout.readline().decode().strip()
    if not line:raise ValueError(pr.stderr.read().decode())
    if line.startswith("D "):
     i,flag,lo,po,u,c=map(int,line.split()[1:]);src=sources[i];assert flag==(8 if i==3 else 65536) and (lo,po,u,c) in src.rows
     data=pr.stdout.read(c);src.f.seek(po);assert data==src.f.read(c)
     pr.stdin.write(b"OK\n"+src.read(lo,u));pr.stdin.flush();continue
    if line=="P":break
    observed.append(line)
   pr.stdin.close();assert pr.wait(timeout=20)==0
   assert observed==wanted,[(a,b) for a,b in zip(observed,wanted) if a!=b][:3]
   masters=[s.split() for s in observed if s.startswith("M ")]
   outputs=[s.split() for s in observed if s.startswith("O ")]
   print(m.path.stem,"PASS cooked material masters",len(masters),"expression slots",sum(int(s[2]) for s in masters),"retained nodes",sum(int(s[3]) for s in masters),"explicit null output",sum(s[2:4]==["1","0"] for s in outputs))
   print("dynamic component resource links",sum(s.startswith("R ") for s in observed),"distinct local skeletal resources",sum(s.startswith("K ") for s in observed))
   print("material graph witness SHA256",hashlib.sha256("\n".join(observed).encode()).hexdigest())
  finally:
   if pr.poll() is None:pr.kill();pr.wait()
if __name__=="__main__":
 root,decoder,probe=map(pathlib.Path,sys.argv[1:]);g=MaterialGraphOracle(root,decoder)
 for key in expected:g.verify(Map(root/(key+".upk"),decoder),probe)
