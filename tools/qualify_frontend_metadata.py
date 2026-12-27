#!/usr/bin/env python3
"""Private startup and shell metadata witnesses from actual installed packages.
No game payload saved. External test-only decoder; native parser owns no codec.
Output is aggregate counts, names of import package roots and selected classes."""
import hashlib,pathlib,struct,subprocess,sys
from qualify_chunk_map import oracle
root,reader,codec=map(pathlib.Path,sys.argv[1:4]); closure="--closure" in sys.argv[4:]
profile='(version 1)(allow default)(deny network*)(deny file-write*)(deny file-read* (subpath "/Users/veland") (subpath "/Volumes/Media") (subpath "/Volumes/Games/SteamLibrary"))'
def decode(b,raw):
 q=subprocess.run(["/usr/bin/sandbox-exec","-p",profile,str(codec),str(raw)],input=b,capture_output=True,timeout=8)
 assert not q.returncode and len(q.stdout)==raw
 return q.stdout
def inspect(buf,raw):
 magic,version,lic,h=struct.unpack_from("<IHHI",buf); assert (magic,version,lic,h)==(0x9e2a83c1,845,120,len(buf))
 def name(off):
  n=struct.unpack_from("<i",buf,off)[0]; w=2 if n<0 else 1; end=off+4+abs(n)*w
  assert 0<abs(n)<=1025 and end<=h and not any(buf[end-w:end])
  return buf[off+4:end-w].decode("utf-16-le" if w==2 else "latin-1"),end
 _,p=name(12); flags,nn,no,ne,eo,ni,io,dep,guid,ig,eg,thumb=struct.unpack_from("<I11i",buf,p)
 assert no<io<eo<dep<h and guid==h and io+28*ni==eo and dep+4*ne==h and ig==eg==thumb==0
 names=[];p=no
 for _ in range(nn):
  n,p=name(p);p+=8;names.append(n)
 assert p==io
 roots=set();imports=[];exports=[]
 for i in range(ni):
  a,b,c,d,outer,e,f=struct.unpack_from("<7i",buf,io+i*28)
  assert all(0<=idx<nn for idx in (a,c,e)) and all(num>=0 for num in (b,d,f)) and -ni<=outer<=ne
  imports.append((names[e],outer,f))
  if outer==0:roots.add(names[e])
 selected=[]
 p=eo
 for _ in range(ne):
  cl,sup,outer,a,b,arch=struct.unpack_from("<6i",buf,p)
  assert all(-ni<=idx<=ne for idx in (cl,sup,outer,arch)) and 0<=a<nn and b>=0
  sz,off,fl,net=struct.unpack_from("<4i",buf,p+32);assert 0<=net<=1024 and sz>=0 and (not sz or h<=off<=raw-sz)
  if names[a] in ("XComStartupGameInfo","XComMainMenuGame","UIShell","XComShell","UILibrary_Common","UILibrary_XPACK_Common","UILibrary_PerkIcons","XComEngineMaterials","X2_UnitPalettes","X2NarrativeMoments","XPACK_NarrativeMoments","UEFonts"):
   selected.append(f"E {names[a]} {outer} {cl} {sup} {sz}")
  exports.append((names[a],outer,b,cl,sup));p+=68+net*4
 assert p==dep and not any(buf[dep:])
 def object_name(r):return exports[r-1][0] if r>0 else imports[-r-1][0]
 package_roots={n for n,outer,instance,cl,sup in exports if outer==0 and cl and object_name(cl)=="Package" and instance==0}
 classes=[]
 for j,(n,outer,instance,cl,sup) in enumerate(exports):
  if outer==cl==0 and n in ("XComStartupGameInfo","XComMainMenuGame","UIShell"):
   children=sum(q[1]==j+1 for q in exports)
   classes.append(f"S {n} {object_name(sup) if sup else 'None'} {children}")
 return nn,ni,ne,roots,selected,package_roots,classes
def verify(name):
 path=root/(name+".upk")
 with path.open("rb") as f:outer=struct.unpack("<II",f.read(8))==(0x9e2a83c1,2097152)
 with path.open("rb") as f:
  if outer:
   magic,bs,compressed,raw=struct.unpack("<4I",f.read(16));assert magic==0x9e2a83c1 and bs==2097152 and 0<raw<=256*1024**2
   table=list(struct.iter_unpack("<II",f.read(8*((raw+bs-1)//bs))));assert sum(c for c,u in table)==compressed and sum(u for c,u in table)==raw
   rows=[];lp=0;pp=f.tell()
   for c,u in table:rows.append((lp,pp,u,c));lp+=u;pp+=c
   assert pp==path.stat().st_size
   flag=65536;head=bytearray();header=None
  else:
   h,rows,delta=oracle(path);flag,ns,header,firstl,firstp,raw,nb=h;assert flag==8 and delta==16*ns
   prefix=f.read(firstp);units=struct.unpack_from("<i",prefix,12)[0];q=16+abs(units)*(2 if units<0 else 1);gen=struct.unpack_from("<i",prefix,q+64)[0];k=q+68+12*gen+8
   head=bytearray(prefix[:k+8]+prefix[k+8+16*ns:]);assert len(head)==firstl
  pr=subprocess.Popen([str(reader),str(path),"outer" if outer else "internal"],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
  try:
   for logical,physical,unpacked,packed in rows:
    if header is not None and logical>=header:break
    assert pr.stdout.readline().decode().split()==["D",str(flag),str(logical),str(physical),str(unpacked),str(packed)]
    b=pr.stdout.read(packed);f.seek(physical);assert b==f.read(packed) and len(b)==packed and packed!=unpacked
    out=decode(b,unpacked)
    if header is None: header=struct.unpack_from("<I",out,8)[0]; assert 32<=header<=16*1024**2
    head.extend(out[:header-len(head)])
    pr.stdin.write(b"OK\n"+out);pr.stdin.flush()
   nn,ni,ne,roots,selected,package_roots,classes=inspect(head,raw)
   digest=hashlib.sha256(head).hexdigest()
   assert pr.stdout.readline().decode().strip()==f"H {digest} {nn} {ni} {ne}"
   native=[]
   while True:
    out=pr.stdout.readline().decode().strip()
    if out=="P":break
    if not out:raise ValueError(pr.stderr.read().decode())
    native.append(out)
   assert native==["I "+n for n in sorted(roots)]+selected+["R "+n for n in sorted(package_roots)]+classes
   pr.stdin.close();assert pr.wait(timeout=10)==0
   print(name,"metadata SHA",digest,"names/imports/exports",nn,ni,ne,flush=True)
   print(" roots",", ".join(sorted(roots)),flush=True)
   for row in selected+classes:print(" ",row,flush=True)
   return roots,package_roots
  finally:
   if pr.poll() is None:pr.kill();pr.wait()
seed=("core","engine","xcomgame","startup","startup_loc_int","xcomshell","uicollection_shell_sf","gfxshellcomponents_sf","3duibp_shell","xpack_shell_chosen","xpack_shell_intro")
done={n:verify(n) for n in seed}
if closure:
 # This is a bounded candidate graph, not live load tracing or mod precedence.
 files={p.stem.casefold():p.stem for p in root.glob("*.upk") if not p.is_symlink()}
 attempted=set(done);rejected={}
 for iteration in range(2):
  roots=set().union(*(r for r,e in done.values()))
  exported=set().union(*(e for r,e in done.values()))
  candidates=set()
  for n in roots:
   # Filename match is candidate only; do not guess a winner for multiple routes.
   for k in (n.casefold(),n.casefold()+"_sf"):
    if k in files:candidates.add(files[k])
  pending=sorted(candidates-attempted)
  if len(pending)>48:raise ValueError("frontend candidate bound")
  for n in pending:
   attempted.add(n)
   try:done[n]=verify(n)
   except (ValueError,AssertionError,TypeError,struct.error,EOFError) as e:
    rejected[n]=type(e).__name__+":"+str(e)[:160]
  print("wave",iteration+1,"qualified",len(done),"rejected",len(rejected),flush=True)
 roots=set().union(*(r for r,e in done.values()))
 for n in sorted(roots):
  exact=[p for p,(r,e) in sorted(done.items()) if n in e]
  candidate=[files[k] for k in (n.casefold(),n.casefold()+"_sf") if k in files]
  print("root",n,"qualified exact package exports",exact,"filename candidates",candidate,flush=True)
 print("rejections",rejected,flush=True)
