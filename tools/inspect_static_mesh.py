#!/usr/bin/env python3
"""Independent sequential single-LOD render geometry oracle for actual mesh resources."""
from inspect_component_preload import ComponentOracle,fingerprint
from inspect_world_graph import Map,expected
import hashlib,struct,math,pathlib,subprocess,sys
class StaticMeshOracle(ComponentOracle):
 def witness(self,m):
  refs={};external={};component=0
  for line in super().witness(m):
   row=line.split()
   if row[0]=="C":component=int(row[1])
   if row[:2]==["V","StaticMesh"] and row[4]=="ObjectProperty":
    mesh=int(row[9])
    if mesh>0:assert component not in refs;refs[component]=mesh
    elif mesh<0:assert component not in external;external[component]=mesh
  rows=[]
  for r in sorted(set(refs.values())):
   assert self.mapclass_identity(m,m.ex[r][2])==("Engine","StaticMesh")
   b=m.read(*m.extents[r]);p=4;body=None;seen=set()
   def name():
    nonlocal p
    i,j=struct.unpack_from("<ii",b,p);p+=8;assert j==0;return m.names[i][1:].decode("ascii")
   while True:
    f=name()
    if f=="None":break
    assert f not in seen;seen.add(f)
    kind=name();n,i=struct.unpack_from("<II",b,p);p+=8;assert i==0
    if f=="BodySetup":assert kind=="ObjectProperty" and n==4;body=struct.unpack_from("<i",b,p)[0]
    elif f in ("LightMapCoordinateIndex","LightMapResolution"):assert kind=="IntProperty" and n==4
    else:assert f in ("UseSimpleRigidBodyCollision","UseSimpleBoxCollision","UseSimpleLineCollision") and kind=="BoolProperty" and n==0 and b[p] in (0,1);n=1
    p+=n
   bounds=struct.unpack_from("<7f",b,p);assert all(math.isfinite(x) for x in bounds) and min(bounds[3:])>=0
   nr=struct.unpack_from("<i",b,p+28)[0];assert nr>=0 and (body is None or nr==body)
   if nr:assert self.mapclass_identity(m,m.ex[nr][2])==("Engine","RB_BodySetup")
   collision=struct.unpack_from("<6f",b,p+32);assert all(math.isfinite(x) for x in collision) and all(collision[i]<=collision[i+3] for i in range(3));p+=56
   def bulk(w):
    nonlocal p
    width,n=struct.unpack_from("<II",b,p);p+=8;assert width==w and p+n*w<=len(b);raw=b[p:p+n*w];p+=n*w;return n,raw
   bulk(6);bulk(8)
   header=struct.unpack_from("<10i",b,p);assert header[:8]==(18,0,0,0,1,0,0,0);p+=40
   sections=header[-1];assert 1<=sections<=64;sectionRows=[];covered=0
   for j in range(sections):
    sec=struct.unpack_from("<13i",b,p);p+=53;material=sec[0];assert material!=0 and (material in m.ex or material in m.im) and sec[1:4]==(1,1,1)
    a,n,lo,hi=sec[4:8];assert a==covered and n>0 and lo<=hi and sec[8:12]==(j,1,a,n);covered+=n*3
    sectionRows.append((material,a,n,lo,hi))
   positionOffset=p;stride,count=struct.unpack_from("<II",b,p);p+=8;assert stride==12 and count>=3
   n,positions=bulk(12);assert n==count
   assert all(math.isfinite(x) for x in struct.unpack("<"+"f"*(3*count),positions))
   uv,vs,n,full=struct.unpack_from("<4I",b,p);p+=16;assert n==count and 1<=uv<=8 and full in (0,1) and vs==8+uv*(8 if full else 4)
   n,tuv=bulk(vs);assert n==count
   cs,cn=struct.unpack_from("<2I",b,p);p+=8;colors=b""
   if cs or cn:assert cs==4 and cn==count;n,colors=bulk(4);assert n==count
   n=struct.unpack_from("<I",b,p)[0];p+=4;assert n==count
   n,indices=bulk(2);assert n==covered and n%3==0
   ix=struct.unpack("<"+"H"*n,indices);assert max(ix)<count
   for _,a,nt,lo,hi in sectionRows: assert min(ix[a:a+nt*3])>=lo and max(ix[a:a+nt*3])<=hi
   tail=b[p:];rows.append("M "+" ".join(map(str,[r,nr,positionOffset,count,n,sections,uv,vs,full,2,len(colors),len(tail),*map(fingerprint,(positions,tuv,colors,indices,tail))])))
   rows.extend("S "+" ".join(map(str,sec)) for sec in sectionRows)
  assert len(set(refs.values()))=={"xcomshell":19,"xpack_shell_intro":41}[m.path.stem]
  return rows+[f"L {r} {v}" for r,v in sorted(refs.items())]+[f"X {r} {v}" for r,v in sorted(external.items())]+["N invalid position width refused","N invalid triangle index refused","P"]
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
   if observed!=expected:
    for a,b in zip(observed,expected):
     if a!=b:raise ValueError((a,b))
    raise ValueError("row length mismatch")
   rows=[row.split() for row in observed if row.startswith("M ")]
   print(m.path.stem,"PASS",len(rows),"actual StaticMesh resources",sum(int(r[4]) for r in rows),"positions",sum(int(r[5]) for r in rows)//3,"triangles",sum(int(r[6]) for r in rows),"material sections",sum(row.startswith("L ") for row in observed),"local component instances",sum(row.startswith("X ") for row in observed),"unresolved external instances",sum(int(r[12]) for r in rows),"opaque tail bytes")
   print("actual StaticMesh geometry SHA256",hashlib.sha256("\n".join(observed).encode()).hexdigest())
  finally:
   if pr.poll() is None:pr.kill();pr.wait()
if __name__=="__main__":
 root,decoder,probe=map(pathlib.Path,sys.argv[1:4]);g=StaticMeshOracle(root,decoder)
 for key in expected:g.verify(Map(root/(key+".upk"),decoder),probe)
