#!/usr/bin/env python3
"""Read-only private test. Independently verify actual field chain, script extent
and function/state prefixes from exact installed xcomgame wrapper bytes.
No raw game bytes retained. External codec reference, same for both readers."""
import collections,hashlib,struct,subprocess,sys,pathlib
path,reader,decoder=map(pathlib.Path,sys.argv[1:4]);defaults="--defaults" in sys.argv[4:];bytecode="--bytecode" in sys.argv[4:]
profile='(version 1)(allow default)(deny network*)(deny file-write*)(deny file-read* (subpath "/Users/veland") (subpath "/Volumes/Media") (subpath "/Volumes/Games/SteamLibrary"))'
with path.open("rb") as f:
 magic,bs,packed,raw=struct.unpack("<4I",f.read(16));assert magic==0x9e2a83c1 and bs==2097152
 table=list(struct.iter_unpack("<II",f.read(8*((raw+bs-1)//bs)))); offsets=[];p=f.tell()
 for c,u in table:offsets.append(p);p+=c
 assert p==path.stat().st_size and sum(c for c,u in table)==packed and sum(u for c,u in table)==raw
 cache=collections.OrderedDict()
 def block(i):
  if i not in cache:
   c,u=table[i];f.seek(offsets[i]);b=f.read(c);assert len(b)==c and c!=u
   q=subprocess.run(["/usr/bin/sandbox-exec","-p",profile,str(decoder),str(u)],input=b,capture_output=True,timeout=8)
   assert q.returncode==0 and len(q.stdout)==u;cache[i]=q.stdout
   if len(cache)>4:cache.popitem(last=False)
  cache.move_to_end(i);return cache[i]
 def read(off,n):
  assert 0<=off<=raw-n and 0<=n<=16*1024**2;out=bytearray()
  while n:
   i,k=divmod(off,bs);b=block(i);take=min(n,len(b)-k);assert take>0;out.extend(b[k:k+take]);off+=take;n-=take
  return out
 h=struct.unpack_from("<I",read(0,12),8)[0];header=read(0,h)
 def name(off):
  n=struct.unpack_from("<i",header,off)[0];w=2 if n<0 else 1;end=off+4+abs(n)*w;assert 0<abs(n)<=1025 and end<=h and not any(header[end-w:end])
  return header[off+4:end-w].decode("utf-16-le" if w==2 else "latin-1"),end
 _,p=name(12);_,nn,no,ne,eo,ni,io,dep,*_=struct.unpack_from("<I11i",header,p);names=[];p=no
 for _ in range(nn):n,p=name(p);names.append(n);p+=8
 assert p==io
 imports=[names[struct.unpack_from("<i",header,io+28*i+20)[0]] for i in range(ni)]
 exports=[];children=collections.defaultdict(set);p=eo
 for i in range(ne):
  cl,sup,outer,n,instance,arch=struct.unpack_from("<6i",header,p);size,off,flags,net=struct.unpack_from("<4i",header,p+32)
  exports.append((names[n],cl,sup,outer,size,off));children[outer].add(i+1);p+=68+4*net
 assert p==dep
 def obj(n):return exports[n-1][0] if n>0 else imports[-n-1] if n<0 else "None"
 def field(r):
  name,cl,sup,outer,size,off=exports[r-1];kind=obj(cl);z=read(off,size)
  base=4 if not cl else 12
  if cl:
   n,i=struct.unpack_from("<ii",z,4);assert names[n]=="None" and not i
  nxt=struct.unpack_from("<i",z,base)[0];assert not nxt or nxt in children[outer]
  super_=child=so=mem=data=count=token=flags=0;tail=base+4
  if not cl or kind in ("Function","State"):
   nxt,super_,scriptText,child,cppText,line,textpos,mem,data=struct.unpack_from("<9i",z,base)
   assert super_==sup and not scriptText and not cppText and (not child or child in children[r]) and 0<=data<=mem
   so=base+36;tail=so+data;assert tail<=size
   if kind=="Function":
    assert size-tail==15;token,prec,flags,n,i=struct.unpack_from("<HBIii",z,tail);assert 0<=n<nn and i>=0
   else:
    count=struct.unpack_from("<i",z,tail+10)[0];assert 0<=count<=2048 and tail+14+12*count<=size
    for i in range(count):
     n,instance,ref=struct.unpack_from("<3i",z,tail+14+i*12);assert 0<=n<nn and instance>=0 and ref>0 and obj(exports[ref-1][1])=="Function"
    if kind=="State":assert tail+14+12*count==size
  line=f"F {r} {name} {kind} {size} {nxt} {super_} {child} {so} {mem} {data} {tail} {size-tail} {count} {token} {flags} "+hashlib.sha256(z).hexdigest()
  return line,nxt,child,kind,data,token
 expected=[];totals=collections.Counter();selected={"XComStartupGameInfo","XComMainMenuGame","XComMainMenuGameInfoNativeBase","XComGameInfo","XComShell","UIShell","UIScreen","UIPanel"}
 def walk(owner,child,depth):
  assert depth<=16;visited=set()
  while child:
   assert child not in visited;visited.add(child)
   line,nxt,sub,kind,data,token=field(child);expected.append(line);totals[kind]+=1;totals["script_bytes"]+=data;totals["nonzero_native_token"]+=bool(token)
   if kind in ("Function","State"):walk(child,sub,depth+1)
   child=nxt
  assert visited==children[owner]
  expected.append(f"C {owner} {len(visited)}")
  totals["fields"]+=len(visited)
 if bytecode:
  for r,(n,cl,sup,outer,sz,off) in enumerate(exports,1):
   if outer<=0 or obj(outer) not in ("XComStartupGameInfo","XComMainMenuGame") or n not in ("InitGame","PendingMatch"):continue
   b=read(off,sz);memory,data=struct.unpack_from("<ii",b,40);code=b[48:48+data];p=0;mem=0;tokens=0;object_refs=0;name_refs=0;labels=0;native=0;ended=False;has_labels=False;label_start=0;boundaries=set();targets=[]
   def fname():
    global p,mem
    i,num=struct.unpack_from("<ii",code,p);assert 0<=i<nn and num>=0;p+=8;mem+=8;return names[i],num
   def args(depth):
    global p,mem,tokens
    while code[p]!=0x16:expr(depth+1)
    boundaries.add(mem);p+=1;mem+=1;tokens+=1
   def expr(depth=0):
    global p,mem,tokens,object_refs,name_refs,labels,native,ended,has_labels,label_start
    assert depth<=16 and not ended and p<len(code);boundaries.add(mem);op=code[p];p+=1;mem+=1;tokens+=1
    if op in (0,0x48,0x1c):
     ref=struct.unpack_from("<i",code,p)[0];assert 0<ref<=ne;p+=4;mem+=8;object_refs+=1
     if op==0x1c:assert obj(exports[ref-1][1])=="Function";args(depth)
     else:assert exports[ref-1][3]==r and obj(exports[ref-1][1]).endswith("Property")
    elif op in (0x1b,0x37,0x21):
     fname();name_refs+=1
     if op!=0x21:args(depth)
    elif op==4:assert obj(cl)=="Function";expr(depth+1)
    elif op in (8,11,0x17,0x25,0x26,0x27,0x28,0x2a):pass
    elif op==0x0c:
     assert obj(cl)=="State" and not depth and not has_labels and mem==struct.unpack_from("<H",b,48+data+4)[0];has_labels=True;label_start=mem-1
     while True:
      label,num=fname();target=struct.unpack_from("<I",code,p)[0];p+=4;mem+=4
      if label=="None":assert not num and target==65535;break
      assert target<memory;targets.append(target);labels+=1
    elif op==0x53:assert not depth and p==len(code);ended=True
    else:
     raise ValueError("unqualified startup opcode")
   while p<len(code):expr()
   assert ended and p==data and mem==memory and all(t<label_start and t in boundaries for t in targets) and (obj(cl)!="State" or has_labels)
   expected.append(f"B {r} {obj(outer)} {n} {data} {memory} {tokens} {object_refs} {name_refs} {labels} {native} "+hashlib.sha256(code).hexdigest())
   totals["methods"]+=1;totals["stored_bytes"]+=data;totals["memory_bytes"]+=memory;totals["tokens"]+=tokens;totals["object_refs"]+=object_refs;totals["name_refs"]+=name_refs;totals["labels"]+=labels;totals["native_calls"]+=native
  expected.append(f"P {totals['methods']}")
 elif defaults:
  for r in sorted(children[0]):
   if obj(r) not in selected or exports[r-1][1]:continue
   n,_,_,_,size,at=exports[r-1];ref=struct.unpack_from("<i",read(at,size),size-4)[0]
   dn,cl,sup,outer,dsz,dat=exports[ref-1];assert ref>0 and cl==r and outer==0 and dn=="Default__"+n
   b=read(dat,dsz);p=4;tags=[]
   def fn(p):
    name,i=struct.unpack_from("<ii",b,p);assert 0<=name<nn and i>=0;return names[name],i
   while True:
    pn,inst=fn(p);p+=8
    if pn=="None":assert inst==0 and p==dsz;break
    typ,ti=fn(p);p+=8;sz,idx=struct.unpack_from("<ii",b,p);p+=8;assert not ti and sz>=0 and idx>=0
    if typ=="BoolProperty":assert sz==0 and b[p] in (0,1);vo=p;p+=1
    else:
     if typ=="ByteProperty":
      assert sz==8;en,ei=fn(p);assert en!="None" and ei==0;p+=8
     vo=p
     if typ in ("ByteProperty","NameProperty"):assert sz==8;fn(p)
     elif typ=="ObjectProperty":assert sz==4 and -ni<=struct.unpack_from("<i",b,p)[0]<=ne
     elif typ in ("IntProperty","FloatProperty"):assert sz==4
     elif typ=="StrProperty":
      units=struct.unpack_from("<i",b,p)[0];w=2 if units<0 else 1;assert abs(units)<=16384 and 4+abs(units)*w==sz and (not units or not any(b[p+sz-w:p+sz]))
     else:raise ValueError("tag profile")
     p+=sz
    assert p<=dsz;tags.append(f"T {pn} {inst} {typ} {idx} {vo} {sz}");totals[typ]+=1
   expected.append(f"O {r} {ref} {dsz} {len(tags)} "+hashlib.sha256(b).hexdigest());expected.extend(tags)
   totals["defaults"]+=1;totals["tags"]+=len(tags)
  expected.append(f"P {totals['defaults']} {totals['tags']}")
 else:
  for r in sorted(children[0]):
   if obj(r) not in selected or exports[r-1][1]:continue
   line,nxt,child,kind,data,token=field(r);expected.append(line);totals["classes"]+=1
   walk(r,child,0)
  expected.append(f"P {totals['classes']} {totals['fields']}")
 pr=subprocess.Popen([str(reader),str(path)],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
 try:
  received=[]
  while True:
   line=pr.stdout.readline().decode().strip()
   if not line:raise ValueError(pr.stderr.read().decode())
   if line.startswith("D "):
    flag,lo,po,u,c=map(int,line.split()[1:]);i=lo//bs;assert flag==65536 and lo==i*bs and po==offsets[i] and (c,u)==table[i]
    b=pr.stdout.read(c);f.seek(po);assert b==f.read(c)
    pr.stdin.write(b"OK\n"+block(i));pr.stdin.flush();continue
   received.append(line)
   if line.startswith("P "):break
  assert received==expected
  pr.stdin.close();assert pr.wait(timeout=10)==0
  for l in received:print(l)
  print("PASS",dict(totals))
  print("ordered witness SHA256",hashlib.sha256("\n".join(received).encode()).hexdigest())
 finally:
  if pr.poll() is None:pr.kill();pr.wait()
