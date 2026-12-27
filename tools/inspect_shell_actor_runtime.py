#!/usr/bin/env python3
"""Private actual-data VM harness; independent physical wrapper byte oracle,
class/function/path lookup, no game process and no native behavior fabricated."""
import collections,hashlib,pathlib,struct,subprocess,sys
from qualify_cross_package import ansi,import_path,metadata,read_name,CLASS
from qualify_wotc_metadata import EXPECTED
root,reader,decoder=map(pathlib.Path,sys.argv[1:])
profile='(version 1)(allow default)(deny network*)(deny file-write*)(deny file-read* (subpath "/Users/veland") (subpath "/Volumes/Media") (subpath "/Volumes/Games/SteamLibrary"))'
aliases=["Core","Engine","XComGame"]
class Source:
 def __init__(self,name):
  self.path=root/(name.lower()+".upk");assert hashlib.file_digest(self.path.open("rb"),"sha256").hexdigest()==EXPECTED[name.lower()][0]
  self.f=self.path.open("rb");tag,self.bs,packed,self.raw=struct.unpack("<4I",self.f.read(16));assert tag==0x9e2a83c1 and self.bs==2097152
  self.rows=list(struct.iter_unpack("<II",self.f.read(8*((self.raw+self.bs-1)//self.bs))));self.offsets=[];p=self.f.tell()
  for c,u in self.rows:self.offsets.append(p);p+=c
  assert p==self.path.stat().st_size;self.cache=collections.OrderedDict()
  hdr=struct.unpack_from("<I",self.block(0),8)[0];h=self.read(0,hdr);self.im,self.ex=metadata(h)
  units=struct.unpack_from("<i",h,12)[0];q=16+abs(units)*(2 if units<0 else 1)
  _,nn,no,ne,eo,ni,io,dep,*_=struct.unpack_from("<I11i",h,q)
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
 candidates=[q for q in current if kind(target,q)==s.im[r][2]]
 assert len(candidates)==1
 return target,candidates[0]
def child(parent,n,want):
 i,r=parent;s=sources[i];refs=s.children[(r,ansi(n))]
 if not refs:return None
 assert len(refs)==1 and kind(i,refs[0])==(ansi("Core"),ansi(want))
 return i,refs[0]
def sup(r):return resolve(r[0],sources[r[0]].sup[r[1]])
def method(cls,state,n):
 for current in (state,cls):
  while current:
   q=child(current,n,"Function")
   if q:return q
   current=sup(current)
 return None
from inspect_world_map import Map
mapped=Map(root/"xcomshell.upk",decoder)
world=next(r for r,(o,n,c) in mapped.ex.items() if o==0 and symbol(n)=="TheWorld");level=next(r for r,(o,n,c) in mapped.ex.items() if o==world and symbol(n)=="PersistentLevel");info=next(r for r,(o,n,c) in mapped.ex.items() if o==level and symbol(n)=="WorldInfo")
e=sources[1];a=child((1,0),"Actor","Class");manager=child((1,0),"X2LocalEnvMapManager","Class");shell=child((2,0),"XComShell","Class")
# Actual Level actor roster including null slots, and actual runtime
# insertion source order (world=1, level=2, WorldInfo=3).
raw=mapped.read(*mapped.extents[level]);own,roster=struct.unpack_from("<ii",raw,12);ids=struct.unpack_from("<"+"i"*roster,raw,20);assert own==level and ids[0]==info
positive=sum(bool(r) for r in ids);handle=positive+3
def tags(s,raw):
 p=4
 while True:
  n,i=struct.unpack_from("<ii",raw,p);p+=8;name=symbol((s.names[n],i))
  if name=="None":assert p==len(raw);return
  n,i,size,index=struct.unpack_from("<4i",raw,p);p+=16;k=symbol((s.names[n],i))
  if k in ("ByteProperty","StructProperty"):p+=8
  if k=="BoolProperty":size=1
  assert p+size<=len(raw);yield name,k,raw[p:p+size];p+=size
chain=[];cl=manager;values={}
while cl:chain.append(cl);cl=sup(cl)
for cl in reversed(chain):
 s=sources[cl[0]];raw=s.payload(cl[1]);cd=struct.unpack_from("<i",raw,len(raw)-4)[0];values.update({n:(k,v) for n,k,v in tags(s,s.payload(cd))})
assert "Components" not in values and "CollisionComponent" not in values
assert symbol((e.names[struct.unpack_from("<i",values["CollisionType"][1])[0]],0))=="COLLIDE_CustomDefault"
for n in ("bCollideActors","bCollideWorld","bCollideWhenPlacing","bStatic","bNoDelete","bDeleteMe","bGameRelevant","InitialState"):assert n not in values
def code(r):
 s=sources[r[0]];raw=s.payload(r[1]);n=struct.unpack_from("<I",raw,44)[0];return raw[48:48+n]
for name in ("GainedChild","PostBeginPlay"):assert code(method(manager,None,name))==bytes((4,11,83))
assert code(method(shell,None,"CheckRelevance"))[:13]==bytes.fromhex("0711007201ce6900002a160427")
assert code(method(manager,None,"SetInitialState"))[:8]==bytes.fromhex("142d01eb68000027")
number=1
while any(o==level and symbol(n)=="X2LocalEnvMapManager" and n[1]==number for r,(o,n,c) in mapped.ex.items()):number+=1
wanted=[f"W {world} {level} {info} {roster}",f"A {handle} X2LocalEnvMapManager {number} 2 3 3 {len(values)} 1 1 1 1 0 0 1 {roster+1} 1",f"O 1 {handle}"]
# Independent actual GRI CDO overlay, exact source late callback chain,
# and roster-derived matching class count (not a global native iterator).
gri=child((2,0),"XComShellGRI","Class")
gline=[];q=gri;gf={}
while q:gline.append(q);q=sup(q)
for q in reversed(gline):
 src=sources[q[0]];cd=struct.unpack_from("<i",src.payload(q[1]),len(src.payload(q[1]))-4)[0]
 gf.update({n:(k,v) for n,k,v in tags(src,src.payload(cd))})
assert gf["Components"]==("ArrayProperty",bytes(4)) and "CollisionComponent" not in gf
assert gf["m_iMPTurnTimeSeconds"]==("IntProperty",struct.pack("<I",120))
assert gf["m_iMPMaxSquadCost"]==("IntProperty",struct.pack("<I",10000))
sp=method(gri,None,"PostBeginPlay");assert qualified(sp)=="XComGame.XComShellGRI.PostBeginPlay"
def parent_call(q):
 b=code(q);assert b[0]==0x1c and b[5]==0x16
 return resolve(q[0],struct.unpack_from("<i",b,1)[0])
xp=parent_call(sp);ep=parent_call(xp)
assert qualified(xp)=="XComGame.XComGameReplicationInfo.PostBeginPlay" and qualified(ep)=="Engine.GameReplicationInfo.PostBeginPlay"
cb=code(ep);pc=cb.index(bytes.fromhex("2f613920"));assert pc==81
pri=resolve(ep[0],struct.unpack_from("<i",cb,pc+4)[0]);assert qualified(pri)=="Engine.PlayerReplicationInfo"
team=resolve(ep[0],struct.unpack_from("<i",cb,119)[0]);assert qualified(team)=="Engine.TeamInfo"
count=0;teamcount=0
for r in ids:
 if not r:continue
 _,_,cl=mapped.ex[r];assert cl<0
 outer,n,c=mapped.im[cl];assert c==CLASS
 anchor,pkgname,anchorclass=(mapped.im if outer<0 else mapped.ex)[outer];assert anchor==0
 if outer>0:assert symbol(mapped.im[anchorclass][1])=="Package"
 pkg=aliases.index(symbol(pkgname));target=child((pkg,0),symbol(n),"Class");assert target
 while target:
  if target==pri:count+=1;break
  if target==team:teamcount+=1;break
  target=sup(target)
gnum=1
while any(o==level and symbol(n)=="XComShellGRI" and n[1]==gnum for r,(o,n,c) in mapped.ex.items()):gnum+=1
sc=resolve(2,struct.unpack("<i",gf["SoundManagerClassToSpawn"][1])[0]);assert qualified(sc)=="XComGame.XComTacticalSoundManager"
sl=[];q=sc;sf={}
while q:sl.append(q);q=sup(q)
for q in reversed(sl):
 src=sources[q[0]];cdo=struct.unpack_from("<i",src.payload(q[1]),len(src.payload(q[1]))-4)[0]
 sf.update({n:(k,v) for n,k,v in tags(src,src.payload(cdo))})
banks=struct.unpack_from("<i",sf["WiseSoundBankNames"][1])[0];assert banks==10
pre=method(sc,None,"PreBeginPlay");assert qualified(parent_call(pre))=="Engine.Actor.PreBeginPlay"
spc=code(pre).index(bytes.fromhex("192e"));assert spc==29
assert count==teamcount==0 and cb.endswith(bytes.fromhex("3130040b53"))
wanted.extend([f"G {handle+1} XComShellGRI {gnum} 2 0 3 {len(gf)} {spc} {count} {teamcount} {roster+3} 1", f"S {handle+2} XComTacticalSoundManager 2 {handle+1} {len(sf)} {banks}", f"X {roster+1} 0 1"])
# Independent actual installed engine config layer, class CDOs and
# native-owned content pointer declaration, without native audio loading.
import re
cfgroot=root.parent
def key(path):
 section=re.findall(r"(?m)^\[Engine\.Engine\]\s*$([\s\S]*?)(?=^\[|\Z)",path.read_text());assert len(section)==1
 values=re.findall(r"(?m)^GameEngine\s*=\s*([^\r\n]+)",section[0]);assert len(values)==1;return values[0].strip()
assert key(cfgroot.parent/"engine/config/baseengine.ini")=="Engine.GameEngine"
assert key(cfgroot/"config/defaultengine.ini")=="XComGame.XComEngine"
def overlay(cl):
 fields={};chain=[];q=cl
 while q:chain.append(q);q=sup(q)
 for q in reversed(chain):
  src=sources[q[0]];cdo=struct.unpack_from("<i",src.payload(q[1]),len(src.payload(q[1]))-4)[0]
  fields.update({n:(k,v) for n,k,v in tags(src,src.payload(cdo))})
 cd=struct.unpack_from("<i",sources[cl[0]].payload(cl[1]),len(sources[cl[0]].payload(cl[1]))-4)[0]
 return cd,fields
eng=child((2,0),"XComEngine","Class");red=child((2,0),"RedScreenManager","Class");cm=child((2,0),"XComContentManager","Class")
ec,ef=overlay(eng);rc,rf=overlay(red);cc,cf=overlay(cm)
assert not rf and "ContentManager" not in ef and "m_RedScreenManager" not in ef
for name,target in [("ContentManager",cm),("m_RedScreenManager",red)]:
 f=child(eng,name,"ObjectProperty");assert resolve(f[0],struct.unpack_from("<i",sources[f[0]].payload(f[1]),len(sources[f[0]].payload(f[1]))-4)[0])==target
audio=cf["LoadingMovieAudioEventPaths"][1];n=struct.unpack_from("<i",audio)[0];assert n==11
wanted.insert(0,f"E {eng[1]} {ec} {len(ef)} 2 1 {red[1]} {rc} 3 2 1 {cm[1]} {cc} {len(cf)} {n} 0")
# Local metadata-only resource inventory for actual ContentManager::Init.
# The private decompressor is sandboxed. No event payloads, audio files
# or audio data are retained, played, reconstructed or fetched.
wanted.insert(1,"N 769 ScriptWarning 17592186044416")
# Independent actual clean source-only NameList config and class inventory.
nbase=child((1,0),"NameList","Class");nder=child((2,0),"XComNameList","Class");assert sup(nder)==nbase
assert not overlay(nbase)[1] and not overlay(nder)[1]
field="namelistconfig";nf=nb=0
for d in [cfgroot/"config",cfgroot/"localization/int",cfgroot.parent/"engine/config",cfgroot.parent/"engine/localization/int"]:
 for p in d.iterdir():
  if p.suffix not in (".ini",".int"):continue
  assert p.is_file() and not p.is_symlink();data=p.read_bytes().lower();assert field.encode() not in data and field.encode("utf-16le") not in data;nf+=1;nb+=len(data)
wanted.insert(2,f"L {nf} {nb} {nbase[1]} {nder[1]} 4 5")
classes=["XGLocalizeContext","XGParamTag","XGBulletTag","X2ObjectTag","X2AbilityTag","X2MetricTag","X2PhotoboothTag"]
tagrows=[]
for i,name in enumerate(classes):
 cl=child((2,0),name,"Class");_,f=overlay(cl)
 if i:
  value=f["Tag"][1];tc=struct.unpack_from("<i",value)[0];assert tc==len(value)-4 and value[-1]==0;tagrows.append(f"{6+i}:{value[4:-1].decode('ascii')}")
 else:assert not f
wanted.insert(3,"T 6 "+" ".join(tagrows))
evt=child((2,0),"X2EventManager","Class");an=child((2,0),"AnalyticsManager","Class")
_,ed=overlay(evt);_,ad=overlay(an);wanted.insert(4,f"M 13 {evt[1]} {len(ed)} 14 {an[1]} {len(ad)}")
# Independent actual compiled metadata oracle; first callback builds only
# the local metric key set, then registers 40 unique local delegates.
import mmap
binary=cfgroot.parent.parent.parent/"XCOM 2 WotC.app/Contents/MacOS/XCOM 2 WotC"
with binary.open("rb") as source, mmap.mmap(source.fileno(),0,access=mmap.ACCESS_READ) as mm:
 def literal(off):
  target=off+7+struct.unpack_from("<i",mm,off+3)[0];end=mm.find(b"\0",target,target+256);assert end>target;return mm[target:end].decode("ascii")
 names=[]
 for i in range(351):
  off=0x12a2ae2+i*22;assert off+7+struct.unpack_from("<i",mm,off+3)[0]==0x340fe90+16*i
  names.append(literal(off+7))
 assert hashlib.sha256(b"\0".join(x.encode() for x in names)).hexdigest()=="2cc5cb83bc4e1ddeb51735fc28b63ba677c7e21e5913e1903d1b7eb3c27ffd72"
 rows=[]
 for i in range(40):
  if i<22:a=0x8c2192+i*86;b=a+24;c=a+76
  elif i==22:a=0x8c28f6;b=0x8c2911;c=0x8c2945
  elif i==23:a=0x8c28f6;b=0x8c2963;c=0x8c2997
  else:a=0x8c29a1+(i-24)*86;b=a+24;c=a+(70 if i==39 else 76)
  cb,event,mode=literal(a),literal(b),struct.unpack_from("<I",mm,c+6)[0];assert mode==1 and method(an,None,cb)
  rows.append((event.lower(),cb))
 assert len(set(x[0] for x in rows))==40 and len(set(x.lower() for x in names))==351
 fingerprint=14695981039346656037
 def add(s):
  global fingerprint
  for b in s.encode("ascii")+b"\0":fingerprint=((fingerprint^b)*1099511628211)&0xffffffffffffffff
 for name in sorted(x.lower() for x in names):add(name)
 for evt,cb in sorted(rows):
  for v in (evt,cb,"XComGame.AnalyticsManager","1","50"):add(v)
 wanted.insert(5,f"Y 351 40 1 {fingerprint}")
 # Independent callback/event extraction from actual native LEA sequence,
 # with exact source class methods and final ProcessEvent OnInit.
 tracker=child((2,0),"X2AchievementTracker","Class");_,td=overlay(tracker)
 native_start,native_end=0x8e9030,0x8eb554
 strings=[]
 for off in range(native_start,native_end-7):
  if mm[off:off+3]!=bytes.fromhex("488d35"):continue
  dest=off+7+struct.unpack_from("<i",mm,off+3)[0]
  if 0x28f7300<=dest<0x28f7d00:strings.append(literal(off))
 assert len(strings)==63
 trows=[]
 for i in range(21):
  cb,category,event=strings[i*3:i*3+3];assert category=="XComGame.X2AchievementTracker" and method(tracker,None,cb)
  trows.append((event.lower(),cb,category,"45" if i==4 else "50"))
 fingerprint=14695981039346656037
 for row in trows:
  for v in row:add(v)
 shared=len(set(x[0] for x in trows)&set(x[0] for x in rows))
 on=method(tracker,None,"OnInit");assert on and len(code(on))==478
 wanted.insert(6,f"J 15 {tracker[1]} {len(td)} 21 {shared} {on[1]} {len(code(on))} {fingerprint}")
# Independent actual source date CDO/config and group-name records. No
# profile read: original Engine getter reads the not-yet-assigned field.
date=child((2,0),"X2StrategyGameRulesetDataStructures","Class");_,dd=overlay(date)
cdates={k:struct.unpack("<i",dd[k][1])[0] for k in ("START_YEAR","START_MONTH","START_DAY")}
import re
cf=re.findall(r"(?ms)^\[XComGame\.X2StrategyGameRulesetDataStructures\]\r?$.*?(?=^\[|\Z)",(cfgroot/"config/defaultgamedata.ini").read_text(encoding="utf-8-sig"));assert len(cf)==1
assert all(re.findall(r"(?m)^"+k+r"=(\d+)\r?$",cf[0])==[str(v)] for k,v in cdates.items())
assert "XComProfileSettings" not in ef
oncode=code(on);groups=[]
for i in range(len(oncode)-8):
 if oncode[i]==0x21:
  ix,num=struct.unpack_from("<ii",oncode,i+1)
  if num==0 and 0<=ix<len(sources[2].names):groups.append(symbol((sources[2].names[ix],0)))
assert len(groups)==7
assert len(code(method(date,None,"SetTime")))==201
year=cdates["START_YEAR"];month=cdates["START_MONTH"];day=cdates["START_DAY"]
wanted.insert(7,"K "+" ".join(f"{year}:{m}:{d}:0" for m,d in ((month,day),(6,1),(7,15),(7,31)))+" "+" ".join(groups)+" 1 1")
card=child((2,0),"X2CardManager","Class");cd,cdfields=overlay(card);assert not cdfields
wanted.insert(8,f"C 16 {card[1]} {cd} {len(cdfields)}")
# Independent original seek-free spawn asset oracle with exact source
# nested archetype ownership and complete serialized fingerprints.
from inspect_world_map import expected as map_expected
map_expected["xcomspawnmanager_sf"]=("d5f90c2585c85dd446181a3dcf28b543d7598257ac3c1a984f0dd396d256c9fa","29ae6920f5c2c56e9a83c4b6555f01d1b6c94b773ab8f91ec8b7426210749d9c")
aim=Map(root/"xcomspawnmanager_sf.upk",decoder)
assert aim.obj(7)=="XComSpawnManager.SpawnManager" and aim.class_name(7)=="XComGame.XComAISpawnManager"
ac=child((2,0),"XComAISpawnManager","Class");acd,af=overlay(ac)
def atags(names,raw,p):
 vals={}
 while True:
  n,j=struct.unpack_from("<ii",raw,p);p+=8;assert j==0;name=symbol((names[n],j))
  if name=="None":return vals,p
  n,j,size,index=struct.unpack_from("<4i",raw,p);p+=16;assert j==0 and index==0;kind=symbol((names[n],j))
  if kind in ("StructProperty","ByteProperty"):p+=8
  if kind=="BoolProperty":size=1
  assert name not in vals and p+size<=len(raw)
  vals[name]=(kind,raw[p:p+size]);p+=size
araw=aim.read(*aim.extents[7]);at,end=atags(aim.names,araw,4);assert end==len(araw)
count=struct.unpack_from("<I",at["LeaderLevelBumps"][1])[0]
h=14695981039346656037;curveRows=[]
for i,field in enumerate(("AlertLevelToPodPointValueModifierCurve","ForceLevelToIdealPodPointValueCurve","NormalizedDistanceToPatrolWeightingCurve")):
 r=i+1;b=aim.read(*aim.extents[r]);assert aim.class_name(r)=="Engine.DistributionFloatConstantCurve" and aim.ex[r][0]==7
 for v in b:h=((h^v)*1099511628211)&0xffffffffffffffff
 cf,end=atags(aim.names,b,8);assert end==len(b)
 name=symbol(aim.ex[r][1]);src=sources[2];ids=src.children[(acd,ansi(name))];assert len(ids)==1;srcid=ids[0]
 if not cf:
  raw=src.payload(srcid);cf,end=atags(src.names,raw,16);assert end==len(raw);names=src.names
 else:names=aim.names
 top,end=atags(names,cf["ConstantCurve"][1],0);assert end==len(cf["ConstantCurve"][1]);np=struct.unpack_from("<I",top["Points"][1])[0]
 dist,end=atags(aim.names,at[field][1],0);assert end==len(at[field][1]) and struct.unpack("<i",dist["Distribution"][1])[0]==r
 nl=struct.unpack_from("<I",dist["LookupTable"][1])[0] if "LookupTable" in dist else 0
 curveRows.append(f"{r}:{srcid}:{np}:{nl}")
for v in araw:h=((h^v)*1099511628211)&0xffffffffffffffff
wanted.insert(9,f"I 18 17 7 {ac[1]} {acd} {len(at)} {count} {h} "+" ".join(curveRows))
wanted.insert(10,f"H 22 {cm[1]} {overlay(cm)[0]} {len(overlay(cm)[1])} 2 0")
# Independently compare exact first event and two tiny metadata-only
# bank objects; native implicit AutoLoad comes from actual AkBank CDO.
map_expected["soundbinks_x2001_intro_sf"]=("bf293def50a3e054d978103b112e3fbcbc45f9bf9f2ff8ccce74d3a48a4bf05c","c84be2a502cac817261d9ddfccaee4ba0d6207f650ca196fcd8b68c4ca3ded23")
evm=Map(root/"soundbinks_x2001_intro_sf.upk",decoder)
assert evm.obj(3)=="SoundBinks_X2001_Intro.X2_001_Intro" and evm.class_name(3)=="Engine.AkEvent" and evm.extents[3][1]==68
rv=evm.read(*evm.extents[3]);tv,atend=atags(evm.names,rv,4);assert atend==len(rv) and set(tv)=={"RequiredBank","RequiredBankAlt"}
banks=[]
for key in ("RequiredBank","RequiredBankAlt"):
 r=struct.unpack("<i",tv[key][1])[0];assert evm.class_name(r)=="Engine.AkBank" and evm.ex[r][0]==evm.ex[3][0] and evm.extents[r][1]==12
 rv=evm.read(*evm.extents[r]);t,atend=atags(evm.names,rv,4);assert not t and atend==len(rv)
 banks.append(f"{r}:{symbol(evm.ex[r][1])}")
_,bankd=overlay(child((1,0),"AkBank","Class"));assert bankd["AutoLoad"]==("BoolProperty",b"\x01")
wanted.insert(11,f"B 11 0 9 9 {evm.ex[3][0]} 3 "+" ".join(banks)+" 1 0")
from qualify_chunk_map import oracle
ready=0;refused=collections.Counter();ambiguity=0;pos=4;shared=0
def outer_metadata(path):
 with path.open("rb") as f:
  magic,bs,packed,raw=struct.unpack("<4I",f.read(16));assert magic==0x9e2a83c1 and bs==2097152 and raw<256*1024**2
  rows=list(struct.iter_unpack("<II",f.read(8*((raw+bs-1)//bs))));assert sum(c for c,u in rows)==packed and sum(u for c,u in rows)==raw
  out=bytearray();head=None
  for c,u in rows:
   p=subprocess.run(["/usr/bin/sandbox-exec","-p",profile,str(decoder),str(u)],input=f.read(c),capture_output=True,timeout=8)
   assert not p.returncode and len(p.stdout)==u;out.extend(p.stdout)
   if head is None:head=struct.unpack_from("<I",out,8)[0];assert 32<=head<=16*1024**2
   if len(out)>=head:break
 return metadata(out[:head]),hashlib.sha256(out[:head]).hexdigest()
def exact_event(im,ex,package,obj):
 matches=[]
 for r,(outer,name,cls) in ex.items():
  if name!=ansi(obj) or outer<=0:continue
  owner,pname,pc=ex[outer]
  if owner!=0 or pname!=ansi(package):continue
  if import_path(im,pc)!=(ansi("Core"),ansi("Package")):continue
  if import_path(im,cls)==(ansi("Engine"),ansi("AkEvent")):matches.append(r)
 return matches

for _ in range(n):
 units=struct.unpack_from("<i",audio,pos)[0];pos+=4;assert units>0 and audio[pos+units-1]==0
 path=audio[pos:pos+units-1].decode("ascii");pos+=units;package,obj=path.split(".")
 eventfile=root/(package.lower()+"_sf.upk")
 assert eventfile.is_file() and not eventfile.is_symlink()
 hdr,blocks,delta=oracle(eventfile);flag,ns,header,firstl,firstp,*_=hdr;assert flag==8 and delta==16*ns
 with eventfile.open("rb") as f:
  prefix=f.read(firstp);units=struct.unpack_from("<i",prefix,12)[0];p=16+abs(units)*(2 if units<0 else 1);gen=struct.unpack_from("<i",prefix,p+64)[0];k=p+68+12*gen+8
  buf=bytearray(prefix[:k+8]+prefix[k+8+16*ns:]);assert len(buf)==firstl
  for lo,po,raw,packed in blocks:
   if len(buf)>=header:break
   assert lo==len(buf);f.seek(po);piece=f.read(packed);assert len(piece)==packed
   if piece[:2] not in (bytes.fromhex("8c06"),bytes.fromhex("8c02")):
    refused[piece[:2].hex()]+=1;break
   proc=subprocess.run(["/usr/bin/sandbox-exec","-p",profile,str(decoder),str(raw)],input=piece,capture_output=True,timeout=8)
   if proc.returncode:
    if piece[:2]==bytes.fromhex("8c02"):refused[piece[:2].hex()]+=1;break
    raise ValueError("qualified Kraken header refused")
   assert len(proc.stdout)==raw;buf.extend(proc.stdout)
  if len(buf)<header:continue
  im,ex=metadata(buf[:header]);choices=exact_event(im,ex,package,obj)
  if len(choices)==1:ready+=1;continue
  # Exact seek-free import may have an already resident startup provider.
  # Resolve only the specific full package/object/class path, never a
  # guessed name or alias. Both provider tables remain metadata-only.
  required=(ansi(package),ansi(obj));imports=[r for r,(outer,name,cl) in im.items() if cl==(ansi("Engine"),ansi("AkEvent")) and import_path(im,r)==required]
  if not choices and len(imports)==1:
   (si,se),digest=outer_metadata(root/"startup.upk")
   owner=exact_event(si,se,package,obj)
   if len(owner)==1:
    ready+=1;shared+=1;print("CONTENT_SHARED",package,obj,imports[0],owner[0],digest,flush=True);continue
  ambiguity+=1;print("CONTENT_UNRESOLVED",package,obj,choices,flush=True)
assert pos==len(audio) and ready+sum(refused.values())+ambiguity==n
print("CONTENT_HEADER",n,ready,dict(refused),ambiguity,"shared",shared,flush=True)
pr=subprocess.Popen([str(reader),*[str(s.path) for s in sources],str(mapped.path)],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
try:
 seen=[];qseen=False
 while True:
  line=pr.stdout.readline().decode().strip()
  if not line:raise ValueError(pr.stderr.read().decode())
  if line.startswith("D "):
   i,flag,lo,po,u,c=map(int,line.split()[1:])
   if i in (3,4,5):
    source=mapped if i==3 else aim if i==4 else evm
    assert flag==8 and (lo,po,u,c) in source.rows;raw=pr.stdout.read(c);source.f.seek(po);assert raw==source.f.read(c);out=source.read(lo,u)
   else:
    source=sources[i];j=lo//source.bs;assert flag==65536 and lo==j*source.bs and po==source.offsets[j] and (c,u)==source.rows[j]
    raw=pr.stdout.read(c);source.f.seek(po);assert raw==source.f.read(c);out=source.block(j)
   pr.stdin.write(b"OK\n"+out);pr.stdin.flush();continue
  print(line,flush=True)
  if line.startswith("Q "):
   assert not qseen;qseen=True
   tick,requests,seed,rand=map(int,line.split()[1:]);assert requests==1 and seed==tick&0xffffffff and rand==(((seed*214013+2531011)&0xffffffff)>>16)&0x7fff
  if line.startswith(("E ","N ","L ","T ","M ","Y ","J ","K ","C ","I ","H ","B ","W ","A ","O ","G ","S ","X ")):seen.append(line)
  if line=="P":break
 pr.stdin.close();assert pr.wait(timeout=10)==0;assert qseen and seen==wanted,(seen,wanted)
 print("PASS source registry, actual environment actor and pending GRI callback/rollback")
finally:
 if pr.poll() is None:pr.kill();pr.wait()
 for source in sources:source.f.close()
 mapped.f.close();aim.f.close();evm.f.close()
