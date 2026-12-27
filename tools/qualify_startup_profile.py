#!/usr/bin/env python3
"""Compare native baseline/option AST witnesses with prior independent,
pinned read-only inspection. No raw payloads saved, no game process."""
import ast,collections,hashlib,pathlib,re,struct,subprocess,sys
from qualify_wotc_metadata import EXPECTED
root,reader,decoder,generated,receipt=map(pathlib.Path,sys.argv[1:6])
witnessed=len(sys.argv)==7
if witnessed:
 assert hashlib.file_digest(open(sys.argv[6],"rb"),"sha256").hexdigest()=="850bd43e4cc3b6ef88ecde7ab7e2d80e87023bf3485d8beedad97a65654f9ef3"
 subprocess.run([sys.executable,str(pathlib.Path(__file__).with_name("qualify_constructor_defaults.py")),sys.argv[6]],check=True,stdout=subprocess.DEVNULL)
profile='(version 1)(allow default)(deny network*)(deny file-write*)(deny file-read* (subpath "/Users/veland") (subpath "/Volumes/Media") (subpath "/Volumes/Games/SteamLibrary"))'
aliases=("core","engine","xcomgame")
class Source:
 def __init__(self,name):
  self.path=root/"xcomgame"/"cookedpcconsole"/(name+".upk")
  with self.path.open("rb") as f:assert hashlib.file_digest(f,"sha256").hexdigest()==EXPECTED[name][0]
  self.f=self.path.open("rb");tag,self.bs,packed,self.raw=struct.unpack("<4I",self.f.read(16));assert tag==0x9e2a83c1 and self.bs==2097152
  self.rows=list(struct.iter_unpack("<II",self.f.read(8*((self.raw+self.bs-1)//self.bs))));self.offsets=[];p=self.f.tell()
  for c,u in self.rows:self.offsets.append(p);p+=c
  assert p==self.path.stat().st_size and sum(c for c,u in self.rows)==packed and sum(u for c,u in self.rows)==self.raw
  self.cache=collections.OrderedDict()
 def block(self,i):
  if i not in self.cache:
   c,u=self.rows[i];self.f.seek(self.offsets[i]);b=self.f.read(c);assert len(b)==c and c!=u
   q=subprocess.run(["/usr/bin/sandbox-exec","-p",profile,str(decoder),str(u)],input=b,capture_output=True,timeout=8)
   assert q.returncode==0 and len(q.stdout)==u;self.cache[i]=q.stdout
   if len(self.cache)>4:self.cache.popitem(last=False)
  self.cache.move_to_end(i);return self.cache[i]
lines=receipt.read_text().splitlines();cdos={};lineages=[];properties={};native={};methods=[];cfg={}
for line in lines:
 if line.startswith("CDO "):
  row=ast.literal_eval(line[4:]);cdos[row[0]]=row
 elif line.startswith("lineage "):
  name,rest=line[8:].split(" ",1);chain,baseline=rest.split(" explicit baseline ",1);lineages.append((name,ast.literal_eval(chain),ast.literal_eval(baseline)))
 elif line.startswith("property "):
  _,qualified,_,kind,_,dim,_,flags=line.split();assert dim=="1";properties[qualified.rsplit(".",1)[1]]=(qualified,kind,int(flags,16))
 elif line.startswith("config "):
  label,rest=line[7:].split(" sha ",1);sha,_=rest.split(" selected ",1);cfg[label]=sha
 elif line.startswith("native declaration "):
  _,_,idx,name,*_=line.split();native[int(idx)]=name
 elif line.startswith("option method "):
  pattern=r"option method (\S+) stored/memory (\d+) (\d+) branches (\d+) tokens (\d+) statements (\d+) targets (\[[^\]]*\]) token kinds \d+ sha \w+ symbolic calls .*? formal layout .*? call args/empty counts (.*)"
  match=re.fullmatch(pattern,line);assert match,line
  name,stored,memory,branches,tokens,statements,targets,calls=match.groups()
  methods.append((name,stored,memory,branches,tokens,statements,ast.literal_eval(targets),ast.literal_eval(calls)))
assert len(cdos)==8 and len(lineages)==2 and len(properties)==3 and len(methods)==4 and len(native)==9
base=root/"engine"/"config"/"basegame.ini";installed=root/"xcomgame"/"config"/"defaultgame.ini"
for path,label in ((base,"installed BaseGame.ini"),(installed,"installed DefaultGame.ini"),(generated,"isolated generated XComGame.ini")):
 assert hashlib.sha256(path.read_bytes()).hexdigest()==cfg[label]
expected=[]
for name,chain,baseline in lineages:
 tags=sum(sum(cdos[c][2].values()) for c in chain);opaque=sum(sum(cdos[c][2].get(k,0) for k in ("ArrayProperty","StructProperty")) for c in chain)
 expected.append(f"B {name} {len(chain)} {tags} {opaque}")
 expected.extend("L "+c for c in chain)
 for field in ("MaxPlayers","MaxPlayersAllowed","bUsingArbitration"):
  qualified,kind,flags=properties[field]
  if field in baseline:value,layer,offset=baseline[field]
  else:value,layer,offset="unknown","None",0
  expected.append(f"F {qualified} {kind} {flags} {value} {layer} {offset}")
 expected.append("C matching declared CDO/config witnesses only")
expected.extend(f"N {i} {n}" for i,n in sorted(native.items()))
source=[Source(n) for n in aliases]
pr=subprocess.Popen([str(reader)]+[str(s.path) for s in source]+[str(base),str(installed),str(generated)]+(["witnessed"] if witnessed else []),stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
try:
 observed=[]
 while True:
  line=pr.stdout.readline().decode().strip()
  if not line:raise ValueError(pr.stderr.read().decode())
  if line.startswith("D "):
   i,flag,lo,po,u,c=map(int,line.split()[1:]);s=source[i];j=lo//s.bs
   assert flag==65536 and lo==j*s.bs and po==s.offsets[j] and (c,u)==s.rows[j]
   b=pr.stdout.read(c);s.f.seek(po);assert b==s.f.read(c)
   pr.stdin.write(b"OK\n"+s.block(j));pr.stdin.flush();continue
  observed.append(line)
  if line=="P":break
 pos=0
 assert observed[:len(expected)]==expected;pos=len(expected)
 for name,stored,memory,branches,tokens,statements,targets,calls in methods:
  assert observed[pos]==f"M {name} {stored} {memory} {branches} {tokens} {statements}";pos+=1
  got_j=[];got_a=[]
  while observed[pos].startswith(("J ","A ")):
   v=observed[pos]
   if v.startswith("J "):got_j.append(int(v[2:]))
   else:got_a.append(v)
   pos+=1
  assert got_j==targets and got_a==[f"A {target} {shape[0]} {shape[1]}" for target,shape in calls]
 # The actual option scripts execute genuine nested call prefixes but must
 # stop at the first unimplemented primitive. Independent AST receipt shows
 # GetIntOption -> ParseOption -> GrabOption -> native Left as the first
 # required call. Both inputs are explicit fixtures, not launch state.
 if witnessed:
  witness=observed[pos:]
  assert [r for r in witness if r.startswith("V ")]==["V empty 1  value 16","V nonempty 1  value 24"]
  assert "T witnessed decimal cast" in witness and "T return Engine.GameInfo.GetKeyValue" in witness
  classes=("XComStartupGameInfo","XComMainMenuGame")
  assert [r for r in witness if r.startswith("Q ")]==[f"Q {name} Engine.GameInfo.{field} {flags} {v} {tag}" for name in classes for field,flags,v,tag in (("GameDifficulty",278528,1,104),("MaxSpectators",278528,2,216),("MaxSpectatorsAllowed",0,32,244))]
  gate="unconstructed GWorld: actual AActor::execSpawn -> UWorld::SpawnActor"
  assert [r for r in witness if r.startswith("I ")]==[f"I {name} {fixture} 0 {gate}" for name in classes for fixture in ("empty","nonempty")]
  assert [r for r in witness if r.startswith("U provisional declared ")]==[f"U provisional declared CDO/config fixture assignment Engine.GameInfo.{field} = {v}" for name in classes for n in (16,24) for field,v in (("MaxPlayers",n),("MaxSpectators",2),("GameDifficulty","1.000000" if n==16 else "3.000000"))]
  assert witness.count("U declared GameSpeed option empty; skipped actual Engine.GameInfo.SetGameSpeed at exact branch target 265")==4
  assert witness.count("U assignment dependency Engine.GameInfo.TimeLimit via GetIntOption and native Max index 250")==4
  assert [r for r in witness if r.startswith("U provisional constructor-backed")]==[f"U provisional constructor-backed default fixture assignment Engine.GameInfo.TimeLimit = {n}" for name in classes for n in (0,15)]
  assert witness.count("U resolved actual Actor.Spawn class Engine.BroadcastHandler, seven omitted arguments, CDO tag 508")==4
  assert witness[-1]=="P"
  print("\n".join(witness))
  pr.stdin.close();assert pr.wait(timeout=10)==0
  print("PASS actual package option method results and declared startup assignment/next blocker witnesses")
  print("ordered actual startup witness SHA256",hashlib.sha256("\n".join(observed).encode()).hexdigest())
  sys.exit(0)
 for fixture in ("empty","nonempty"):
  assert observed[pos]==f"V {fixture} 0 unverified native semantics: Core.Object.Left (index 128, omitted 0)";pos+=1
  trace=["T enter Engine.GameInfo.GetIntOption","T call Engine.GameInfo.ParseOption","T enter Engine.GameInfo.ParseOption","T call Engine.GameInfo.GrabOption","T enter Engine.GameInfo.GrabOption","T native declaration Core.Object.Left index 128 omitted 0"]
  assert observed[pos:pos+len(trace)]==trace;pos+=len(trace)
 assert observed[pos:]==["P"]
 pr.stdin.close();assert pr.wait(timeout=10)==0
 print("\n".join(observed))
 print("PASS actual declared CDO/config baseline and exact option AST statement/call shapes against independent inspection")
 print("ordered profile witness SHA256",hashlib.sha256("\n".join(observed).encode()).hexdigest())
finally:
 if pr.poll() is None:pr.kill();pr.wait()
 for s in source:s.f.close()
