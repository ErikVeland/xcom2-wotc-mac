#!/usr/bin/env python3
"""Read-only installed Mach-O native registration identity witness.
No patched binary, copied routine bytes, game launch or native execution."""
import bisect,hashlib,mmap,pathlib,struct,sys
path,receipt=map(pathlib.Path,sys.argv[1:])
with path.open("rb") as f:
 m=mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ)
 magic,cput,sub,ty,ncmds,sz,*_=struct.unpack_from("<8I",m,0)
 assert magic==0xfeedfacf and cput==0x01000007 and ty==2
 p=32;segs={};sects={};function_starts=None
 for i in range(ncmds):
  cmd,n=struct.unpack_from("<2I",m,p);assert n>=8 and p+n<=32+sz
  if cmd==0x19:
   _,_,name,vm,vms,off,size,_,_,ns,_=struct.unpack_from("<II16sQQQQIIII",m,p)
   seg=name.rstrip(b"\0").decode();segs[seg]=(vm,vms,off,size)
   for j in range(ns):
    fields=struct.unpack_from("<16s16sQQIIIIIIII",m,p+72+j*80)
    sects[(seg,fields[0].rstrip(b"\0").decode())]=fields
  elif cmd==0x26:function_starts=struct.unpack_from("<4I",m,p)[2:]
  p+=n
 assert function_starts
 text=sects["__TEXT","__text"];string=sects["__TEXT","__cstring"];data=sects["__DATA","__data"]
 assert segs["__TEXT"][0]==0x100000000
 def va_to_offset(addr,length=1):
  for vm,vms,off,size in segs.values():
   if vm<=addr and addr-vm<=size and length<=size-(addr-vm):return off+addr-vm
  raise ValueError("unmapped VA")
 def extent(addr):
  i=bisect.bisect_left(starts,addr);assert i+1<len(starts) and starts[i]==addr,"not an LC_FUNCTION_STARTS entry"
  return starts[i+1]-addr
 off,size=function_starts;addr=segs["__TEXT"][0];starts=[];v=shift=0
 for x in m[off:off+size]:
  v|=(x&127)<<shift
  if x&128:shift+=7;assert shift<64;continue
  if not v:break
  addr+=v;starts.append(addr);v=shift=0
 ids={}
 for line in receipt.read_text().splitlines():
  if line.startswith("native declaration "):
   _,_,index,name,*_=line.split();ids[int(index)]=name
 assert len(ids)==9
 revision=hashlib.sha256(m).hexdigest()
 assert revision=="850bd43e4cc3b6ef88ecde7ab7e2d80e87023bf3485d8beedad97a65654f9ef3","unsupported executable revision"
 print("installed binary SHA256",revision,"function starts",len(starts))
 registered={}
 for index,name in sorted(ids.items()):
  assert name.startswith("Core.Object.")
  symbol=("UObjectexec"+name.rsplit(".",1)[1]).encode()+b"\0"
  names=[];pos=string[4];end=pos+string[3]
  while True:
   pos=m.find(symbol,pos,end)
   if pos<0:break
   if pos==string[4] or m[pos-1]==0:names.append(string[2]+pos-string[4])
   pos+=len(symbol)
  matches=[]
  for ptr in names:
   off=data[4];end=off+data[3];key=struct.pack("<Q",ptr)
   while True:
    off=m.find(key,off,end)
    if off<0:break
    if off%8==0 and off+24<=end:
     fn,adj=struct.unpack_from("<QQ",m,off+8)
     if text[2]<=fn<text[2]+text[3] and adj==0 and fn in starts:matches.append((data[2]+off-data[4],fn))
    off+=8
  assert len(matches)==1,(name,matches)
  row,fn=matches[0];length=extent(fn);assert 0<length<=65536
  raw=m[va_to_offset(fn,length):va_to_offset(fn,length)+length]
  # Second physical member-pointer witness independent of the name row:
  # a function pointer plus zero adjustment in the later pointer-only run.
  ptr=struct.pack("<QQ",fn,0);p=data[4];duplicates=[]
  while True:
   p=m.find(ptr,p,data[4]+data[3])
   if p<0:break
   if p%8==0 and data[2]+p-data[4]!=row+8:duplicates.append(hex(data[2]+p-data[4]))
   p+=8
  registered[index]=fn
  print("native",index,name,"registration",hex(row),"routine",hex(fn),"length",length,"sha",hashlib.sha256(raw).hexdigest(),"secondary member pointers",duplicates)
 print("PASS exact native registration names, unique rows and real x86 function starts; no behavior inferred")

 # Two independent registration tables: decoded RIP-relative SIMD member
 # pointer stores in installed initializer code, and the Core script names.
 gn=0x1035f7d40; gc=0x103607d50
 slots={gn+16*i:("native",i) for i in (*registered,56,74)}
 slots[gc+16*0x4a]=("cast",0x4a)
 stores={key:[] for key in slots.values()}
 p=text[4];end=p+text[3]
 while True:
  p=m.find(bytes.fromhex("0f28"),p,end)
  if p<0:break
  if p+14<=end and m[p+7:p+9]==bytes.fromhex("0f29") and m[p+2]==m[p+9] and m[p+2]&0xc7==5:
   ip=text[2]+p-text[4]
   src=ip+7+struct.unpack_from("<i",m,p+3)[0]
   dst=ip+14+struct.unpack_from("<i",m,p+10)[0]
   if dst in slots:
    fn,adj=struct.unpack_from("<QQ",m,va_to_offset(src,16))
    assert adj==0
    length=extent(fn);assert 0<length<=65536
    stores[slots[dst]].append((ip,src,dst,fn,length))
  p+=1
 for key,rows in sorted(stores.items()):
  assert len(rows)==1,(key,rows)
  ip,src,dst,fn,length=rows[0]
  if key[0]=="native" and key[1] in registered:assert fn==registered[key[1]]
  print("dispatch",key,"initializer",hex(ip),"member",hex(src),"slot",hex(dst),"routine",hex(fn),"extent",length,"routine SHA256",hashlib.sha256(m[va_to_offset(fn,length):va_to_offset(fn,length)+length]).hexdigest())
 assert stores[("native",74)][0][3]==0x100b71990
 assert stores[("native",56)][0][3]==0x100b756a0
 assert stores[("cast",0x4a)][0][3]==0x100b76c00
 print("PASS exact numeric native and cast slot registration identities, independent script/name agreement")
