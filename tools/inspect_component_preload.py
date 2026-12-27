#!/usr/bin/env python3
"""Independent actual component preload record oracle, no live game execution."""
from inspect_world_graph import Graph,Map,expected,nm,profile
import hashlib,struct,collections,subprocess,sys,pathlib
def fingerprint(data):
 h=14695981039346656037
 for b in data:h=((h^b)*1099511628211)&((1<<64)-1)
 return h
class ComponentOracle(Graph):
 def witness(self,m):
  actors={int(r.split()[1]) for r in m.witness() if r.startswith("A ") and int(r.split()[1])}
  pending=[]
  for r,(owner,n,c) in m.ex.items():
   if owner not in actors or c>=0:continue
   pkg,name=self.mapclass_identity(m,c)
   if pkg not in self.aliases:continue
   j=self.aliases.index(pkg)
   if not self.sources[j].children[(0,(b"\x01"+name.encode(),0))]:continue
   cls,cdo=self.cls(pkg,name)
   if not any(self.name(q)=="Core.Component" for q in self.chain(cls)):continue
   pending.append((r,owner,cls,cdo))
  rows={};total=0
  for r,owner,cls,cdo in sorted(pending,key=lambda v:m.extents[v[0]][0]):
   raw=m.read(*m.extents[r]);total+=len(raw);z,word=struct.unpack_from("<ii",raw);assert z==0 and word>=0;p=8
   def readname():
    nonlocal p
    i,n=struct.unpack_from("<ii",raw,p);p+=8;assert 0<=i<len(m.names) and n>=0;return m.names[i][1:].decode("ascii"),n
   fields=[]
   while True:
    name,num=readname()
    if name=="None":assert num==0;break
    kind,tn=readname();assert not tn;n,index=struct.unpack_from("<ii",raw,p);p+=8;assert n>=0 and index>=0
    if kind in ("StructProperty","ByteProperty"):readname()
    prop,decl,db=self.field(cls,name,kind,num,index);refs=[]
    if kind=="BoolProperty":assert n==0 and raw[p] in (0,1);n=1
    if kind=="ObjectProperty":assert n==4;refs=[struct.unpack_from("<i",raw,p)[0]]
    if kind=="ArrayProperty":
     assert len(db)==52 and n>=4;s=self.sources[prop[0]];inner=struct.unpack_from("<i",db,48)[0];assert s.ex[inner][0]==prop[1]
     ik=nm(s.im[s.ex[inner][2]][1]);count=struct.unpack_from("<I",raw,p)[0];assert count<=65536
     if ik in ("ObjectProperty","ComponentProperty"):assert n==4+4*count;refs=list(struct.unpack_from("<"+"i"*count,raw,p+4))
     else:assert ik=="StructProperty"
    assert all(t==0 or t in m.ex or t in m.im for t in refs)
    assert p+n<=len(raw)
    fields.append(f"V {name} {num} {index} {kind} {prop[0]} {prop[1]} {n} {fingerprint(raw[p:p+n])}"+''.join(f" {t}" for t in refs));p+=n
   rows[r]=[f"C {r} {owner} {self.name(cls)} {cdo} {word} {len(fields)} {len(raw)-p} {fingerprint(raw[p:])}",*fields]
  assert len(rows)=={"xcomshell":291,"xpack_shell_intro":309}[m.path.stem]
  return [x for r in sorted(rows) for x in rows[r]]+[f"Z {len(rows)} {total}","N nonzero component template prefix refused","P"]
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
   refs=[int(v) for row in observed if row.startswith("V ") for v in row.split()[9:]]
   tails=[int(row.split()[-2]) for row in observed if row.startswith("C ")]
   print(m.path.stem,"PASS",next(row for row in observed if row.startswith("Z ")), "tags",sum(row.startswith("V ") for row in observed),"refs local/import/null",sum(r>0 for r in refs),sum(r<0 for r in refs),sum(r==0 for r in refs),"opaque native tails",sum(t>0 for t in tails),sum(tails))
   print("component preload witness SHA256",hashlib.sha256("\n".join(observed).encode()).hexdigest())
  finally:
   if pr.poll() is None:pr.kill();pr.wait()
if __name__=="__main__":
 root,decoder,probe=map(pathlib.Path,sys.argv[1:4]);g=ComponentOracle(root,decoder)
 for key in expected:g.verify(Map(root/(key+".upk"),decoder),probe)
