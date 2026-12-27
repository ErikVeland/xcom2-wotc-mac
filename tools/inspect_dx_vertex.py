#!/usr/bin/env python3
"""Independent actual source floor vertex instructions vs Metal output oracle."""
from inspect_shader_material_binding import *
import math
from inspect_diffuse_resources import DiffuseOracle, StaticMeshOracle, ComponentOracle
from inspect_static_scene import SceneOracle,matrix,state
def tokens(code):
 n=struct.unpack_from("<I",code,28)[0]
 for off in struct.unpack_from("<"+"I"*n,code,32):
  kind,l=struct.unpack_from("<4sI",code,off)
  if kind==b"SHDR":
   words=struct.unpack_from("<"+"I"*(l//4),code,off+8);assert words[0]==0x10041 and words[1]==len(words);return words[2:]
 raise ValueError("no SHDR")
def parse(w):
 p=0;instructions=[];reads=collections.defaultdict(int)
 while p<len(w):
  op=w[p]&2047;length=(w[p]>>24)&127;end=p+length;p+=1
  if op in (89,95,101,103,104,106,62):p=end;continue
  def operand(dest=False):
   nonlocal p
   t=w[p];p+=1;kind=(t>>12)&255;negative=False
   if t>>31:assert w[p]==0x41;negative=True;p+=1
   if kind==4:
    assert t&3==2;v=struct.unpack("<4f",struct.pack("<4I",*w[p:p+4]));p+=4;return kind,v,(0,1,2,3),negative
   assert ((t>>20)&3)==(2 if kind==8 else 1);reg=w[p];p+=1
   if kind==8:reg=(reg,w[p]);p+=1
   modes=(t>>2)&3
   if dest:assert modes==0;sel=tuple(i for i in range(4) if t&(1<<(i+4)))
   elif modes==1:sel=tuple((t>>(4+2*i))&3 for i in range(4))
   else:assert modes==2;sel=((t>>4)&3,)*4
   return kind,reg,sel,negative
  dest=operand(True);args=[operand() for _ in range({16:2,50:3,54:1,56:2}[op])]
  assert p==end
  for kind,reg,sel,neg in args:
   if kind==8:
    for l in (range(3) if op==16 else dest[2]):reads[reg]|=1<<sel[l]
  instructions.append((op,dest,args))
 return instructions,reads
def evaluate(instructions,v,c):
 r=[[0.]*4 for _ in range(16)];o=[[0.]*4 for _ in range(16)]
 def val(x):
  kind,reg,sel,neg=x
  if kind==4:return reg
  a=r[reg] if kind==0 else v[reg] if kind==1 else o[reg] if kind==2 else c[reg]
  return tuple(a[i]*(-1 if neg else 1) for i in sel)
 for op,dst,args in instructions:
  kind,reg,mask,negative=dst;a=[val(x) for x in args]
  if op==16:q=[sum(a[0][j]*a[1][j] for j in range(3))]*4
  elif op==50:q=[a[0][i]*a[1][i]+a[2][i] for i in range(4)]
  elif op==54:q=a[0]
  else:assert op==56;q=[a[0][i]*a[1][i] for i in range(4)]
  for j in mask:(r if kind==0 else o)[reg][j]=q[j]
 return [x for row in o[:8] for x in row]
def mesh_inputs(m,row):
 p=int(row[3]);n=int(row[4]);stride=int(row[8]);full=int(row[9]);colors=int(row[11]);raw=m.read(*m.extents[int(row[1])])
 pos=list(struct.iter_unpack("<3f",raw[p+16:p+16+n*12]));p+=16+n*12+24
 tang=raw[p:p+n*stride];p+=n*stride+8;col=raw[p+8:p+8+colors] if colors else b""
 values=[]
 for i,x in enumerate(pos):
  b=tang[i*stride:(i+1)*stride];assert len(b)==stride;uv=struct.unpack_from("<2f" if full else "<2e",b,8)
  v=[[0.]*4 for _ in range(16)];v[0]=(*x,1.);v[1]=[z/255 for z in b[:4]];v[2]=[z/255 for z in b[4:8]];v[3]=[z/255 for z in col[i*4:i*4+4]] if colors else [1.]*4;v[4]=[*uv,0.,0.];values.append(v)
 return values
def constants(world,cam):
 def dot(a,b):return sum(x*y for x,y in zip(a,b))
 q=cam.split();t=state();pos=list(map(float,q[12:15]));t["rotation"]=tuple(map(int,q[18:21]));rot=matrix(t)
 front,right,up=rot[:3],rot[4:7],rot[8:11];scale=1/math.tan(float(q[10])*math.pi/360);aspect=1280/720;d=100000/99999
 proj=[[right[j]*scale,up[j]*scale*aspect,front[j]*d,front[j]] for j in range(3)];proj.append([-dot(right,pos)*scale,-dot(up,pos)*scale*aspect,-dot(front,pos)*d-d,-dot(front,pos)])
 # independent Gaussian elimination of the actual 3x3 transform.
 a=[list(world[i*4:i*4+3])+[float(i==j) for j in range(3)] for i in range(3)]
 for i in range(3):
  j=max(range(i,3),key=lambda j:abs(a[j][i]));a[i],a[j]=a[j],a[i];p=a[i][i];assert abs(p)>1e-12;a[i]=[x/p for x in a[i]]
  for j in range(3):
   if j==i:continue
   c=a[j][i];a[j]=[x-c*y for x,y in zip(a[j],a[i])]
 inv=[a[i][3:]+[0.] for i in range(3)]
 x,y,z=world[:3],world[4:7],world[8:11];det=dot(x,[y[1]*z[2]-y[2]*z[1],y[2]*z[0]-y[0]*z[2],y[0]*z[1]-y[1]*z[0]])
 c={(0,i):world[i*4:i*4+4] for i in range(4)}
 c.update({(0,47):[0.]*4,(0,52):[1. if det>=0 else -1.,0.,0.,0.],(1,4):[*pos,1.]})
 c.update({(0,53+i):inv[i] for i in range(3)});c.update({(1,i):proj[i] for i in range(4)})
 return c
if __name__=="__main__":
 root,decoder,probe=map(pathlib.Path,sys.argv[1:4]);out=pathlib.Path(sys.argv[4]);path=root/"refshadercache-pc-d3d-sm4.upk";expected[path.stem]=("31d6216db8e4d88421253299d1dc2d01a7ef90ed72cd205aa1355211c1e2fd12","bc457b6577cd9f1879b84057d69725be6ec5e5d017eab406f11615b22444780e")
 cache=Map(path,decoder);g=DiffuseOracle(root,decoder);m=Map(root/"xpack_shell_intro.upk",decoder);sources=[*g.sources,m,cache];scene,_=SceneOracle.witness(g,m);meshRows={};material={};mesh=None
 for line in StaticMeshOracle.witness(g,m):
  q=line.split()
  if q[0]=="M":mesh=int(q[1]);meshRows[mesh]=q;material[mesh]=[]
  if q[0]=="S":material[mesh].append(int(q[1]))
 overrides={};comp=None
 for line in ComponentOracle.witness(g,m):
  q=line.split()
  if q[0]=="C":comp=int(q[1])
  if q[:2]==["V","Materials"]:overrides[comp]=list(map(int,q[9:]))
 selected={}
 for row in scene:
  actor,comp,mesh=row[:3];ov=overrides.get(comp,[]);refs=[ov[j] if j<len(ov) and ov[j] else r for j,r in enumerate(material[mesh])]
  if 3702 in refs:selected[comp]=(mesh,row[-16:])
 # Independently resolve actual compiled shader GUID from full static key.
 idx,keys,sizes=directory(cache);b=m.read(*m.extents[3702]);p=4
 for f,k,v in tags(b,4,m.names):p+=24+len(v)+(8 if k in ("StructProperty","ByteProperty") else 0)
 p+=8;tail=b[p:];matches=[]
 for n in sizes:
  if n>len(tail):continue
  try:key,k=keyparse(tail[-n:],m.names)
  except (ValueError,struct.error):continue
  if k==n:matches+=keys.get(key,[])
 assert len(matches)==1
 match=[(name,guid) for name,guid in matches[0][1]["FLocalVertexFactory"] if cache.names[name][1:]==b"TBasePassVertexShaderFNoLightMapPolicyFNoDensityPolicy"];assert len(match)==1;name,at,size=idx[match[0][1]];code=cache.read(at,size)
 instructions,reads=parse(tokens(code));want=[f"S 3702 {matches[0][0]} {at} {size} {fingerprint(code)} {len(instructions)}",*[f"C {a} {b} {mask}" for (a,b),mask in sorted(reads.items())]]
 cam=g.camera(m);data={};vertices=0
 for comp,(mesh,w) in sorted(selected.items()):
  v=mesh_inputs(m,meshRows[mesh]);c=constants(w,cam)
  for j,x in enumerate(v):data[(comp,mesh,j)]=evaluate(instructions,x,c);vertices+=1
 pr=subprocess.Popen([str(probe),*[str(x.path) for x in sources],str(out)],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE);observed=[];stats=[];seen=set();worst=0.;maxclip=0.
 try:
  while True:
   line=pr.stdout.readline().decode().strip()
   if not line:raise ValueError(pr.stderr.read().decode())
   if line.startswith("D "):
    i,flag,lo,po,u,c=map(int,line.split()[1:]);src=sources[i];assert flag==(8 if i>=3 else 65536) and (lo,po,u,c) in src.rows
    block=pr.stdout.read(c);src.f.seek(po);assert block==src.f.read(c);pr.stdin.write(b"OK\n"+src.read(lo,u));pr.stdin.flush();continue
   if line.startswith("V "):
    row=line.split();key=tuple(map(int,row[1:4]));assert key not in seen and key in data;seen.add(key);got=list(map(float,row[4:]));exp=data[key];assert len(got)==len(exp)
    for j,(a,b) in enumerate(zip(got,exp)):
     diff=abs(a-b);assert diff<=.004+abs(b)*.00003,(key,j,a,b,diff)
     worst=max(worst,diff)
     if j>=28:maxclip=max(maxclip,diff)
    continue
   if line.startswith("G "):stats.append(line);continue
   if line=="P":break
   observed.append(line)
  pr.stdin.close();assert pr.wait(timeout=15)==0;assert observed==want,(observed,want);assert seen==set(data)
  print("PASS authentic selected DXBC vertex register output",len(selected),"instances",vertices,"vertices",len(instructions),"translated arithmetic instructions",len(reads),"constant register identities",vertices*32,"output lanes")
  print("Independent source/original token max abs",worst,"clip max abs",maxclip)
  print(*stats,sep="\n")
 finally:
  if pr.poll() is None:pr.kill();pr.wait()
