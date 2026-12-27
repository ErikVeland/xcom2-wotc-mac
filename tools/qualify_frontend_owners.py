#!/usr/bin/env python3
"""Exact-path owner candidate qualification over 37 already-qualified installed
frontend metadata headers. Never selects a winner or exports payloads."""
import collections,hashlib,pathlib,struct,subprocess,sys
from qualify_chunk_map import oracle
from qualify_cross_package import ansi,metadata,import_path,export_paths,PACKAGE,CLASS
root,reader,decoder,receipt=map(pathlib.Path,sys.argv[1:5]);mixed="--mixed" in sys.argv[5:]
known={"core":"Core","engine":"Engine","xcomgame":"XComGame","gfxui":"GFxUI","gameframework":"GameFramework","ipdrv":"IpDrv","onlinesubsystemsteamworks":"OnlineSubsystemSteamworks"}
profile='(version 1)(allow default)(deny network*)(deny file-write*)(deny file-read* (subpath "/Users/veland") (subpath "/Volumes/Media") (subpath "/Volumes/Games/SteamLibrary"))'
def decode(b,n):
 q=subprocess.run(["/usr/bin/sandbox-exec","-p",profile,str(decoder),str(n)],input=b,capture_output=True,timeout=8)
 assert q.returncode==0 and len(q.stdout)==n;return q.stdout
def header(path):
 with path.open("rb") as f:
  tag,kind,packed,raw=struct.unpack("<4I",f.read(16));assert tag==0x9e2a83c1
  if kind==2097152:
   table=list(struct.iter_unpack("<II",f.read(8*((raw+kind-1)//kind))));assert sum(c for c,u in table)==packed and sum(u for c,u in table)==raw
   rows=[];lp=0;pp=f.tell()
   for c,u in table:rows.append((lp,pp,u,c));lp+=u;pp+=c
   assert pp==path.stat().st_size
   head=bytearray();h=None
  else:
   info,rows,delta=oracle(path);flag,n,h,firstl,firstp,raw,nb=info;assert flag==8 and delta==16*n
   f.seek(0);prefix=f.read(firstp);units=struct.unpack_from("<i",prefix,12)[0];q=16+abs(units)*(2 if units<0 else 1);gen=struct.unpack_from("<i",prefix,q+64)[0];k=q+68+12*gen+8
   head=bytearray(prefix[:k+8]+prefix[k+8+16*n:]);assert len(head)==firstl
  for lo,po,u,c in rows:
   if h is not None and lo>=h:break
   f.seek(po);b=f.read(c);assert len(b)==c and c!=u;out=decode(b,u)
   if h is None:h=struct.unpack_from("<I",out,8)[0];assert 32<=h<=16*1024**2
   head.extend(out[:h-len(head)])
  return head,raw
def frame_string(s):
 b=s.encode();return struct.pack("<I",len(b))+b
names=[]
for line in receipt.read_text().splitlines():
 if " metadata SHA " in line:
  name,rest=line.split(" metadata SHA ",1);sha=rest.split()[0]
  names.append((name,sha))
assert len(names)==37
tables=[];frame=bytearray(struct.pack("<I",len(names)));aliases=[]
for n,sha in names:
 head,raw=header(root/(n+".upk"));assert hashlib.sha256(head).hexdigest()==sha
 alias=known.get(n,"");aliases.append(ansi(alias) if alias else None)
 frame.extend(frame_string(n+".upk")+frame_string(alias)+frame_string(sha)+struct.pack("<II",raw,len(head))+head)
 tables.append(metadata(head))
roots=collections.defaultdict(list)
def is_package(im,e,r):
 outer,name,cls=e[r]
 return outer==0 and cls<0 and import_path(im,cls)==(ansi("Core"),ansi("Package")) and im[cls][2]==CLASS
for i,(im,e) in enumerate(tables):
 if aliases[i]:roots[aliases[i]].append((i,0))
 for r,(outer,name,cls) in e.items():
  if is_package(im,e,r):roots[name].append((i,r))
# Independent parent/name lookup, no native atom indexing reused.
children=[]
for im,e in tables:
 index=collections.defaultdict(list)
 for r,(outer,name,cls) in e.items():index[(outer,name)].append(r)
 children.append(index)
def exp_cls(i,ref):
 im,e=tables[i];cls=e[ref][2]
 if not cls:return None
 if cls<0:
  p=import_path(im,cls);return p if p and len(p)==2 and im[cls][2]==CLASS else None
 outer,name,parent=e[cls]
 if parent:return None
 if not outer and aliases[i]:return aliases[i],name
 if outer>0 and is_package(im,e,outer):return e[outer][1],name
 return None
def mixed_path(im,e,r):
 reverse=[]
 while r<0:
  outer,name,cls=im[r];reverse.append(name);r=outer
  assert len(reverse)<=len(im)
 if r==0:return None
 depth=0
 while r>0:
  outer,name,cls=e[r];reverse.append(name);depth+=1
  assert depth<=len(e) and depth<=129
  if outer==0:return tuple(reversed(reverse)) if is_package(im,e,r) else None
  r=outer
 return None
mixed_results=collections.Counter()
expected=[]
for i,(im,e) in enumerate(tables):
 for r,(_,_,wanted) in im.items():
  p=import_path(im,r);was_unsupported=p is None;candidates=[]
  if mixed and was_unsupported:p=mixed_path(im,e,r)
  if p is None:kind=1
  elif len(p)==1:kind=0
  elif p[0] not in roots:kind=2
  else:
   kind=3
   for target,anchor in roots[p[0]]:
    current=[anchor]
    for ident in p[1:]:current=[ref for parent in current for ref in children[target][(parent,ident)]]
    for ref in current:
     actual=exp_cls(target,ref);candidates.append((target,anchor,ref,2 if actual is None else 0 if actual==wanted else 1));kind=4
  expected.append((i,-r,kind,tuple(candidates)))
  if was_unsupported:mixed_results[(kind,len(candidates)>1)]+=1
q=subprocess.run([str(reader)]+(["--mixed"] if mixed else []),input=frame,capture_output=True,timeout=60);assert q.returncode==0,q.stderr.decode()
actual=[]
for line in q.stdout.decode().splitlines():
 i,r,k,*c=line.split();actual.append((int(i),int(r),int(k),tuple(tuple(map(int,s.split(":"))) for s in c)))
assert actual==expected
results=collections.Counter();per=collections.defaultdict(collections.Counter);unsupported=collections.Counter()
for i,r,k,c in actual:
 counter=per[names[i][0]];status=("root","unsupported","no-package","no-path","candidate")[k];counter[status]+=1;results[status]+=1
 if k==1:
  im,e=tables[i];ref=-r
  while ref<0 and im[ref][0]:ref=im[ref][0]
  if ref>0:unsupported["positive-export-outer"]+=1
  elif ref<0 and im[ref][2]!=PACKAGE:unsupported["non-package-import-root"]+=1
  else:unsupported["other"]+=1
 if c:
  exact=sum(x[3]==0 for x in c);unverified=sum(x[3]==2 for x in c);different=sum(x[3]==1 for x in c)
  status="exact-unique" if exact==1 and len(c)==1 else "exact-multiple-or-competing" if exact else "unverified-only" if unverified and not different else "mismatch-or-unverified"
  counter[status]+=1;results[status]+=1
  if len(c)>1:counter["multiple-paths"]+=1;results["multiple-paths"]+=1
for name,count in per.items():print(name,dict(sorted(count.items())))
print("all",len(actual),dict(sorted(results.items())))
print("unsupported outer reasons",dict(sorted(unsupported.items())))
print("previously unsupported outcome",dict(sorted(mixed_results.items())))
print("ordered owner candidate SHA256",hashlib.sha256(q.stdout).hexdigest())
