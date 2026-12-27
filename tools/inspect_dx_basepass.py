#!/usr/bin/env python3
"""Independent original five-target base-pass bytecode, actual source UV/colour and BC mip witness."""
from inspect_dx_vertex import *
from inspect_floor_fallback import Outer,resolve
def parse_pixel(code):
 for off in struct.unpack_from("<"+"I"*struct.unpack_from("<I",code,28)[0],code,32):
  if code[off:off+4]==b"SHDR":
   n=struct.unpack_from("<I",code,off+4)[0];w=struct.unpack_from("<"+"I"*(n//4),code,off+8);assert w[0]==0x41;break
 else:raise ValueError()
 p=2;out=[]
 while p<len(w):
  op=w[p]&2047;sat=bool(w[p]&0x2000);length=(w[p]>>24)&127;end=p+length;p+=1
  if op in (106,89,90,88,98,101,104,62):p=end;continue
  def operand(dest=False):
   nonlocal p
   a=w[p];p+=1;kind=(a>>12)&255;modifier=0
   if a>>31:modifier=(w[p]>>6)&255;p+=1;assert modifier in (1,2)
   if kind==4:
    n=1 if a&3==1 else 4;v=struct.unpack("<"+"f"*n,struct.pack("<"+"I"*n,*w[p:p+n]));p+=n
    return kind,v*4 if n==1 else v,(0,1,2,3),modifier
   reg=w[p];p+=1
   if kind==8:reg=(reg,w[p]);p+=1
   mode=(a>>2)&3
   if kind==6:sel=(0,)*4
   elif dest:sel=tuple(i for i in range(4) if a&(1<<(i+4)))
   elif mode==1:sel=tuple((a>>(4+2*i))&3 for i in range(4))
   else:assert mode==2;sel=((a>>4)&3,)*4
   return kind,reg,sel,modifier
  dst=operand(True);args=[operand() for _ in range({0:2,15:2,16:2,49:2,50:3,51:2,52:2,54:1,55:3,56:2,68:1,74:4,75:1}[op])];assert p==end;out.append((op,sat,dst,args))
 return out
def evaluate_basepass(ins,v,samples,constants):
 r=[[0.]*4 for _ in range(6)];o=[[0.]*4 for _ in range(5)];c=constants;coords={}
 def val(x):
  kind,reg,sel,mod=x
  a=reg if kind==4 else r[reg] if kind==0 else v[reg] if kind==1 else o[reg] if kind==2 else c[reg]
  q=[a[i] for i in sel];return [-i for i in q] if mod==1 else [abs(i) for i in q] if mod==2 else q
 for op,sat,dst,args in ins:
  if op==74:
   _,slot,swizzle,_=args[1];coords[slot]=val(args[0]);q=[samples[slot][j] for j in swizzle]
  else:
   a=[val(x) for x in args];q=[]
   for j in range(4):
    x=a[0][j];y=a[1][j] if len(a)>1 else 0;z=a[2][j] if len(a)>2 else 0
    if op in (15,16):v2=sum(a[0][k]*a[1][k] for k in range(2 if op==15 else 3))
    elif op==68:v2=1/math.sqrt(x) if x>0 else float("inf")
    elif op==75:v2=math.sqrt(x) if x>=0 else float("nan")
    else:v2=x+y if op==0 else (-1 if x<y else 0) if op==49 else x*y+z if op==50 else min(x,y) if op==51 else max(x,y) if op==52 else x if op==54 else y if op==55 and x else z if op==55 else x*y
    q.append(v2)
  if sat:q=[min(1,max(0,x)) for x in q]
  kind,reg,mask,_=dst
  for j in mask:(r if kind==0 else o)[reg][j]=q[j]
 return [x for row in o for x in row],coords
def mips(m,r,root,decoder):
 off,n=m.extents[r];b=m.read(off,n);p=4;prop={}
 for k,kind,v in tags(b,4,m.names):
  prop[k]=v;p+=24+len(v)+(8 if kind in ("StructProperty","ByteProperty") else 0)
 p+=8;assert struct.unpack_from("<4I",b,p)==(0,0,0,off+p+16);p+=16;count=struct.unpack_from("<I",b,p)[0];p+=4
 nm=lambda name:m.names[struct.unpack_from("<I",prop[name])[0]][1:].decode()
 fmt=nm("Format");cache=nm("TextureFileCacheName") if "TextureFileCacheName" in prop else "";srgb=prop.get("SRGB",b"\1")[0];out=[];requests={}
 for i in range(count):
  flag,raw,packed,o=struct.unpack_from("<4I",b,p);p+=16;inline=None
  if flag==0:assert raw==packed and o==off+p;inline=b[p:p+packed];p+=packed
  elif flag==33:assert (raw,packed,o)==(0,0xffffffff,0xffffffff)
  else:assert flag==257
  w,h=struct.unpack_from("<2I",b,p);p+=8
  if flag==33 or max(w,h)>1024:continue
  assert raw==((w+3)//4)*((h+3)//4)*(8 if fmt=="PF_DXT1" else 16)
  if flag:
   filename=cache.lower()+".tfc";f=(root/filename).open("rb");f.seek(o);data=f.read(packed);magic,bs,cp,cu,nc,nu=struct.unpack_from("<6I",data);assert magic==0x9e2a83c1 and bs==2097152 and cp==nc==packed-24 and cu==nu==raw;data=data[24:]
   inline=subprocess.run(["/usr/bin/sandbox-exec","-p",profile,str(decoder),str(raw)],input=data,capture_output=True,check=True,timeout=8).stdout;assert len(inline)==raw;requests[(filename,o+24,nc,raw)]=(data,inline)
  out.append((i,w,h,fmt,srgb,inline))
 return out,requests
def bc4(b,i):
 a,z=b[0],b[1];bits=int.from_bytes(b[2:8],"little");idx=(bits>>(3*i))&7
 p=[a,z]+[((7-j)*a+j*z)/7 for j in range(1,7)] if a>z else [a,z]+[((5-j)*a+j*z)/5 for j in range(1,5)]+[0,255]
 return p[idx]/255
def rgb565(v):return (((v>>11)&31)*255/31,((v>>5)&63)*255/63,(v&31)*255/31)
def texel(t,x,y):
 _,w,h,fmt,srgb,b=t;stride=8 if fmt=="PF_DXT1" else 16;x%=w;y%=h;k=((y//4)*((w+3)//4)+x//4)*stride;block=b[k:k+stride];i=(y%4)*4+x%4
 if fmt=="PF_BC5":return [bc4(block[:8],i),bc4(block[8:],i),0,1]
 off=8 if fmt=="PF_DXT5" else 0;v,z,bits=struct.unpack_from("<HHI",block,off);a,c=rgb565(v),rgb565(z);idx=(bits>>(2*i))&3;pal=[a,c]
 if v>z or off:pal.extend([tuple((2*a[j]+c[j])/3 for j in range(3)),tuple((a[j]+2*c[j])/3 for j in range(3))])
 else:pal.extend([tuple((a[j]+c[j])/2 for j in range(3)),(0,0,0)])
 rgb=[v/255 for v in pal[idx]]
 if srgb:rgb=[x/12.92 if x<=.04045 else ((x+.055)/1.055)**2.4 for x in rgb]
 return rgb+[bc4(block[:8],i) if off else 0 if v<=z and idx==3 else 1]
def sample(mip,uv):
 _,w,h,*_=mip;x=uv[0]*w-.5;y=uv[1]*h-.5;ix=math.floor(x);iy=math.floor(y);tx=x-ix;ty=y-iy
 a,b,c,d=[texel(mip,ix+i,iy+j) for j in range(2) for i in range(2)]
 return [(a[i]*(1-tx)+b[i]*tx)*(1-ty)+(c[i]*(1-tx)+d[i]*tx)*ty for i in range(4)]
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
 vs=cache.read(708068398,4572);vi,reads=parse(tokens(vs));cam=g.camera(m);data=[]
 for comp,(mesh,w) in sorted(selected.items()):
  for v in mesh_inputs(m,meshRows[mesh]):
   val=evaluate(vi,v,constants(w,cam));data.append(val[:16])
 pixel=cache.read(709712470,6768);ins=parse_pixel(pixel)
 # Independent actual static key and typed GUID linkage were verified in
 # inspect_floor_uniform. Check exact cached bytecode extent and hash again.
 pReads=collections.defaultdict(int)
 for op,sat,dst,args in ins:
  for kind,reg,sel,mod in args:
   if kind==8:
    for j in (range(2) if op==15 else range(3) if op==16 else dst[2]):pReads[reg]|=1<<sel[j]
 wantHeader=[f"S 3702 858316327 708068398 4572 {fingerprint(vs)} {len(vi)}",*[f"K {a} {b} {mask}" for (a,b),mask in sorted(reads.items())],*[f"PK {a} {b} {mask}" for (a,b),mask in sorted(pReads.items())],f"PS 709712470 6768 {len(ins)}"]
 print("basepass exact constant reads",dict(pReads),flush=True)
 # Verify actual inherited class defaults and original desktop config policy.
 engine=g.sources[1]
 def enums(ref):
  b=engine.payload(ref);n=struct.unpack_from("<I",b,16)[0];assert len(b)==20+8*n
  return [engine.names[i][1:].decode() for i,j in struct.iter_unpack("<ii",b[20:]) if j==0]
 assert enums(8433)[:2]==["TF_Nearest","TF_Linear"] and enums(8434)[0]=="TA_Wrap" and enums(8435)[0]=="TEXTUREGROUP_World"
 cls,cdo=g.cls("Engine","Texture");d={k:(ty,v) for k,ty,v in tags(g.payload((cls[0],cdo)),4,engine.names)}
 assert engine.names[struct.unpack_from("<I",d["Filter"][1])[0]][1:]==b"TF_Linear" and d["SRGB"][1]==b"\1"
 cls,cdo=g.cls("Engine","Texture2D");d2={k:v for k,_,v in tags(g.payload((cls[0],cdo)),4,engine.names)}
 assert not any(k in d or k in d2 for k in ("AddressX","AddressY","LODGroup"))
 def settings(path):
  section="";result={}
  for line in path.read_text().splitlines():
   if line.startswith("["):section=line
   elif section=="[SystemSettings]" and "=" in line and not line.startswith(";"):
    k,v=line.split("=",1);result[k]=v
  return result
 installed= root.parent.parent
 base=settings(installed/"engine/config/baseengine.ini");default=settings(installed/"xcomgame/config/defaultengine.ini")
 assert base["MaxAnisotropy"]=="4" and all("MinMagFilter=aniso,MipFilter=point" in default[k] for k in ("TEXTUREGROUP_World","TEXTUREGROUP_WorldNormalMap"))
 # Exact source paths and fallback source from independently verified original
 # resource and material witnesses, not substituted textures.
 pxs=Outer(root/"xcomgame.upk",decoder);assert resolve(m,-387,pxs,"Texture2D")==165772 and resolve(m,-391,pxs,"Texture2D")==165779
 mipRows=[];requests={};top=[]
 for slot,(s,ref) in enumerate(((pxs,165779),(m,8670),(pxs,165772),(m,8668),(m,8669))):
  ms,req=mips(s,ref,root,decoder);requests.update(req);top.append(ms[0])
  for i,w,h,fmt,srgb,raw in ms:mipRows.append(f"M {slot} {ref} {i} {w} {h} {fmt} {srgb} {fingerprint(raw)}")
 pr=subprocess.Popen([str(probe),*[str(x.path) for x in sources],str(out)],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE);seen=[];rows=[];stats=[];head=[];worst=0.;bcworst=0.;endToEndWorst=0.
 try:
  while True:
   line=pr.stdout.readline().decode().strip()
   if not line:raise ValueError(pr.stderr.read().decode())
   if line.startswith("D "):
    i,flag,lo,po,u,c=map(int,line.split()[1:]);src=sources[i];assert flag==(8 if i>=3 else 65536) and (lo,po,u,c) in src.rows
    block=pr.stdout.read(c);src.f.seek(po);assert block==src.f.read(c);pr.stdin.write(b"OK\n"+src.read(lo,u));pr.stdin.flush();continue
   if line.startswith("T "):
    _,filename,off,nc,raw=line.split();key=(filename,int(off),int(nc),int(raw));assert key in requests;actual,output=requests[key];assert pr.stdout.read(int(nc))==actual;pr.stdin.write(b"OK\n"+output);pr.stdin.flush();continue
   if line.startswith("M "):rows.append(line);continue
   if line.startswith("C "):
    q=line.split();j=int(q[1]);assert j==len(seen);seen.append(j);values=list(map(float,q[2:]));assert len(values)==76 and len(data[j])==16
    assert max(abs(a-b) for a,b in zip(values[:16],data[j]))<.001,(j,values[:16],data[j])
    v=[[0.]*4 for _ in range(16)]
    for i in range(4):v[i]=values[4*i:4*i+4]
    tex=[values[16+i*4:20+i*4] for i in range(5)];gpuCoords=[values[36+i*4:40+i*4] for i in range(5)];result=values[56:]
    # Exact compiled material defaults plus original direct MIC RGBA/scalar overrides.
    constants={(0,26):[0,0,0,0],(0,43):[0,0,0,1],(0,44):list(struct.unpack("<4f",bytes.fromhex("b3f3cd3f2d6f123d2d6f123d0000803f"))),(0,45):[1,1,1,0],(0,46):[4,1,1,0],(0,74):[0,0,0,1],(2,3):[0,0,0,1],(2,4):[0,0,0,1]}
    exp,coords=evaluate_basepass(ins,v,tex,constants);cpuTex=[]
    for i,t in enumerate(tex):
     uv=coords[i][:2];assert max(abs(a-b) for a,b in zip(uv,gpuCoords[i][:2]))<.001,(j,i,uv,gpuCoords[i]);cpu=sample(top[i],uv);cpuTex.append(cpu);err=max(abs(a-b) for a,b in zip(t,cpu));bcworst=max(bcworst,err);assert err<.025,(j,i,t,cpu,err)
    err=max(abs(a-b) for a,b in zip(exp,result));worst=max(worst,err);assert err<.001,(j,exp,result,err)
    cpuResult,_=evaluate_basepass(ins,v,cpuTex,constants);err2=max(abs(a-b) for a,b in zip(cpuResult,result));endToEndWorst=max(endToEndWorst,err2);assert err2<.04,(j,err2);continue
   if line.startswith("G "):stats.append(line);continue
   if line=="P":break
   head.append(line);print(line,flush=True)
  pr.stdin.close();assert pr.wait(timeout=15)==0;assert rows==mipRows and len(seen)==len(data) and head==wantHeader
  print("PASS actual original five-target basepass pixel",len(seen),"source vertices",len(ins),"arithmetic/sample instructions",len(mipRows),"original BC mips",len(selected),"instances");print("Independent BC sampling max abs",bcworst,"original token arithmetic max abs",worst,"end-to-end source BC/pixel max abs",endToEndWorst)
  print(*stats,sep="\n")
 finally:
  if pr.poll() is None:pr.kill();pr.wait()
