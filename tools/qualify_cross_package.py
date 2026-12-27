#!/usr/bin/env python3
"""Check only the exact three authorised installed headers in memory.
Independent Python path/class oracle against native ordered candidates.
Persist counts and timing only, never package bytes or names."""
import argparse
from collections import Counter, defaultdict
import json
from pathlib import Path
import struct
from qualify_wotc_metadata import EXPECTED, check, isolate, verified_header

def u32(b, p):
    return struct.unpack_from("<I", b, p)[0]

def i32(b,p):
    return struct.unpack_from("<i",b,p)[0]

def read_name(b,p):
    count=i32(b,p); size=abs(count); width=1 if count>0 else 2
    raw=b[p+4:p+4+size*width]
    check(count!=0 and len(raw)==size*width and raw[-width:]==bytes(width),"oracle name")
    return bytes([width])+raw[:-width],p+4+size*width

def ansi(text):
    return b"\x01"+text.encode("ascii"),0

PACKAGE=(ansi("Core"),ansi("Package"))
CLASS=(ansi("Core"),ansi("Class"))
ALIASES=[ansi(n) for n in ("Core","Engine","XComGame")]

def metadata(b):
    _, p=read_name(b,12)
    flags,nn,no,ne,eo,ni,io,dep,*_=struct.unpack_from("<12i",b,p)
    names=[]
    p=no
    for _ in range(nn):
        raw,p=read_name(b,p);names.append(raw);p+=8
    check(p==io,"oracle name extent")
    def fname(p):
        n,instance=struct.unpack_from("<2i",b,p)
        check(0<=n<len(names) and instance>=0,"oracle FName")
        return names[n],instance
    imports={}
    for k in range(ni):
        p=io+k*28
        imports[-k-1]=(i32(b,p+16),fname(p+20),(fname(p),fname(p+8)))
    exports={}
    p=eo
    for k in range(ne):
        exports[k+1]=(i32(b,p+8),fname(p+12),i32(b,p))
        p+=68+4*i32(b,p+44)
    check(p==dep,"oracle export extent")
    return imports,exports

def import_path(imports,r):
    result=[]
    while r:
        if r not in imports:return None
        outer,name,cls=imports[r]
        result.append(name)
        if len(result)>len(imports):raise ValueError("oracle cycle")
        if outer==0 and cls!=PACKAGE:return None
        r=outer
    return tuple(reversed(result))

def export_paths(exports):
    # Independent memoized exact paths from signed integer parent references.
    path_cache={0:()}
    for r in exports:
        pending=[];q=r
        while q not in path_cache:
            if q not in exports:break
            pending.append(q)
            check(len(pending)<=len(exports),"oracle cycle")
            q=exports[q][0]
        prefix=path_cache.get(q)
        for entry in reversed(pending):
            prefix=None if prefix is None else prefix+(exports[entry][1],)
            path_cache[entry]=prefix
    table=defaultdict(list)
    for r in exports:
        path=path_cache.get(r)
        if path is not None:table[path].append(r)
    return table

def export_class(package,imports,exports,r):
    cls=exports[r][2]
    if cls==0:return None
    if cls<0:
        p=import_path(imports,cls)
        if p is None or len(p)!=2 or imports[cls][2]!=CLASS:return None
        return p
    outer,name,parent=exports[cls]
    return (package,name) if outer==0 and parent==0 else None

def oracle(headers):
    tables=[metadata(h) for h,_ in headers]
    index=[export_paths(e) for _,e in tables]
    rows=[]
    for imports,exports in tables:
        for r,(_,_,expected_class) in imports.items():
            path=import_path(imports,r)
            if path is None:rows.append([1,[]]);continue
            if len(path)==1:rows.append([0,[]]);continue
            sources=[i for i,alias in enumerate(ALIASES) if alias==path[0]]
            if not sources:rows.append([2,[]]);continue
            matches=[]
            for i in sources:
                for ref in index[i].get(path[1:],[]):
                    ci,ce=tables[i]
                    actual=export_class(ALIASES[i],ci,ce,ref)
                    matches.append([i,ref,2 if actual is None else (0 if actual==expected_class else 1)])
            rows.append([4 if matches else 3,matches])
    return rows,[len(x[0]) for x in tables]

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('package_root', type=Path);p.add_argument('qualified_decoder',type=Path)
    p.add_argument('native_reader',type=Path);a=p.parse_args()
    root=a.package_root.resolve(strict=True)
    headers=[verified_header(root,a.qualified_decoder.resolve(strict=True),n,v) for n,v in EXPECTED.items()]
    frame=b"".join(struct.pack("<II",raw,len(h))+h for h,raw in headers)
    # Fixed executable receives only a byte pipe; count=0 unused by native reader.
    result=json.loads(isolate(a.native_reader.resolve(strict=True),0,frame,root,30))
    rows,counts=oracle(headers)
    check(result["rows"]==rows,"independent oracle mismatch")
    offset=0
    kinds=("packageRoot","unsupportedOuter","noPackage","noPath","candidates")
    classes=("exact","different","unverified")
    for alias,count in zip(("core","engine","xcomgame"),counts):
        subset=rows[offset:offset+count];offset+=count
        k=Counter(kinds[x[0]] for x in subset)
        c=Counter(classes[y[2]] for x in subset for y in x[1])
        multi=sum(len(x[1])>1 for x in subset)
        print(alias,json.dumps({"imports":count,"outcomes":dict(k),"candidateClasses":dict(c),"multiple":multi},sort_keys=True))
    print(json.dumps({"allImports":len(rows),"nativeParseMS":result["parseMS"],"nativeIndexQueryMS":result["indexQueryMS"],"exactOracleMatch":True}))
    print("PASS exact candidate vectors against independent Python parser; aggregate only")
if __name__=="__main__":main()
