#!/usr/bin/env python3
"""Independent bounded actual BSP polygon/triangle oracle, no game launch."""
from inspect_component_preload import ComponentOracle,fingerprint
from inspect_world_graph import Map,expected
import hashlib,struct,math,pathlib,subprocess,sys
def word(f):return struct.unpack("<I",struct.pack("<f",f))[0]
class ModelOracle(ComponentOracle):
 def witness(self,m):
  roster=m.witness();owners={int(r.split()[1]) for r in roster if r.startswith("A ") and int(r.split()[1])}
  level=int(next(r for r in roster if r.startswith("R ")).split()[2]);owners.add(level)
  refs={};comp=None;owner=None
  for line in super().witness(m):
   row=line.split()
   if row[0]=="C":comp=int(row[1]);owner=int(row[2])
   if row[:2]==["V","Brush"]:
    assert row[4]=="ObjectProperty" and len(row)==10;model=int(row[9]);assert model not in refs and m.ex[model][0]==owner;refs[model]=comp
  out=[]
  for r,(o,n,c) in m.ex.items():
   if o not in owners or c>=0 or self.mapclass_identity(m,c)!=("Engine","Model"):continue
   b=m.read(*m.extents[r]);i,j=struct.unpack_from("<ii",b,4);assert m.names[i]==b"\x01None" and j==0
   bound=struct.unpack_from("<7f",b,12);assert all(math.isfinite(x) for x in bound) and min(bound[3:])>=0
   p=40
   def bulk(size):
    nonlocal p
    width,count=struct.unpack_from("<II",b,p);p+=8
    assert width==size and count<=65536 and p+count*width<=len(b)
    records=[b[q:q+width] for q in range(p,p+count*width,width)];p+=count*width;return records
   vectors=bulk(12);vectors=[struct.unpack("<3f",x) for x in vectors]
   points=bulk(12);points=[struct.unpack("<3f",x) for x in points]
   assert all(math.isfinite(x) for vector in vectors+points for x in vector)
   nodes=bulk(64);selfref,surfs=struct.unpack_from("<II",b,p);p+=8
   assert selfref==r and surfs==len(nodes);p+=60*surfs;verts=bulk(24)
   polygons=[];triangles=[];covered=0;poly=[]
   for node in nodes:
    first,surf=struct.unpack_from("<ii",node,16);count=node[54];assert first==covered and count>=3 and 0<=surf<surfs and first+count<=len(verts)
    indices=[struct.unpack_from("<i",v)[0] for v in verts[first:first+count]];assert all(0<=ix<len(points) for ix in indices);covered+=count
    vv=[points[i] for i in indices]
    lo=[min(v[axis] for v in vv) for axis in range(3)];hi=[max(v[axis] for v in vv) for axis in range(3)]
    polygons.append("B "+" ".join(map(str,[*map(word,lo+hi),*indices])))
    for i in range(1,count-1):triangles.append(f"T {indices[0]} {indices[i]} {indices[i+1]}")
   assert covered==len(verts) and (o==level or r in refs)
   out.extend([f"M {r} {o} {len(vectors)} {len(points)} {len(nodes)} {surfs} {len(verts)} {len(triangles)} {len(b)-p} {fingerprint(b[p:])} {refs.get(r,0)}" ,"DIMS "+" ".join(map(str,map(word,bound))),*["F "+" ".join(map(str,map(word,v))) for v in vectors],*["Q "+" ".join(map(str,map(word,v))) for v in points],*polygons,*triangles])
  assert sum(x.startswith("M ") for x in out)=={"xcomshell":3,"xpack_shell_intro":4}[m.path.stem]
  return out+["N invalid model width refused","N invalid model point reference refused","P"]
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
   print(m.path.stem,"PASS",len(rows),"actual model objects",sum(int(r[4]) for r in rows),"points",sum(int(r[5]) for r in rows),"polygons",sum(int(r[8]) for r in rows),"triangles",sum(int(r[9]) for r in rows),"opaque tail bytes")
   print("actual model geometry SHA256",hashlib.sha256("\n".join(observed).encode()).hexdigest())
  finally:
   if pr.poll() is None:pr.kill();pr.wait()
if __name__=="__main__":
 root,decoder,probe=map(pathlib.Path,sys.argv[1:4]);g=ModelOracle(root,decoder)
 for key in expected:g.verify(Map(root/(key+".upk"),decoder),probe)
