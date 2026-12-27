#!/usr/bin/env python3
"""Bounded read-only package-envelope census of the exact enabled mod baseline.
No decompression, executable loading, asset extraction or content distribution.
Only aggregate profiles are printed."""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import struct
import os

MAGIC=0x9E2A83C1
BLOCKS={128*1024,2*1024*1024}
MAX_ROWS=32768
EXTENSIONS={".upk",".u",".umap"}

def classify(f, length):
    fixed=f.read(16)
    if len(fixed)!=16:return ("truncated",0,0)
    magic,second,third,fourth=struct.unpack("<4I",fixed)
    if magic!=MAGIC:return ("non-UE3-magic",0,0)
    if second not in BLOCKS:
        version,licensee=second&65535,second>>16
        if 32<=third<=length:
            return (f"plain-{version}/{licensee}",0,0)
        return (f"unknown-header-{version}/{licensee}",0,0)
    block=second; compressed,raw=third,fourth
    rows=(raw+block-1)//block
    if not 1<=rows<=MAX_ROWS or 16+8*rows+compressed!=length:
        return (f"invalid-wrapper-{block}",0,0)
    table=f.read(rows*8)
    if len(table)!=rows*8:return (f"invalid-wrapper-{block}",0,0)
    parsed=list(struct.iter_unpack("<II",table))
    if (sum(c for c,u in parsed)!=compressed or sum(u for c,u in parsed)!=raw
        or any(c==0 or c>block+4096 or u!=min(block,raw-i*block) for i,(c,u) in enumerate(parsed))):
        return (f"invalid-wrapper-{block}",0,0)
    types=Counter()
    first=16+rows*8
    for c,u in parsed:
        if c==u:types["stored"]+=1
        else:
            if c<2:return (f"invalid-wrapper-{block}",0,0)
            f.seek(first)
            prefix=f.read(2)
            if len(prefix)!=2:return (f"invalid-wrapper-{block}",0,0)
            # Known WotC reference shape only; no codec assertion from magic.
            types["type6-hint" if prefix in (b"\x8c\x06",b"\xcc\x06") else "other-prefix"]+=1
        first+=c
    return (f"wrapper-{block}:"+",".join(sorted(types)),rows,raw)

def internal_chunks(f,length):
    """UE3 845 summary and logical→physical chunk extent inventory only.
    Return None for a non-summary outer wrapper. No decompression."""
    f.seek(0)
    b=f.read(min(65536,length))
    if len(b)<16:return None
    magic,v,h,units=struct.unpack_from("<IIIi",b)
    if magic!=MAGIC or v&65535!=845:return None
    q=16+abs(units)*(2 if units<0 else 1)
    if not 0<abs(units)<=1024 or q+68>len(b):raise ValueError("summary folder")
    gen=struct.unpack_from("<i",b,q+64)[0]
    if not 0<=gen<=100:raise ValueError("summary generations")
    pos=q+68+gen*12+8
    if pos+8>len(b):raise ValueError("summary compression")
    flags,count=struct.unpack_from("<Ii",b,pos)
    if flags not in (0,2,8) or not 0<=count<=8192 or pos+8+count*16>len(b) or (flags==0)!=(count==0):
        raise ValueError("summary compression flags/count")
    chunks=[struct.unpack_from("<4i",b,pos+8+i*16) for i in range(count)]
    if any(u<0 or us<=0 or c<pos+8+count*16 or cs<=0 or c+cs>length for u,us,c,cs in chunks):
        raise ValueError("chunk range")
    if any(chunks[i][0]+chunks[i][1]>chunks[i+1][0] or chunks[i][2]+chunks[i][3]>chunks[i+1][2] for i in range(count-1)):
        raise ValueError("chunk overlap/order")
    if h<32 or (not chunks and h>length) or (chunks and h>max(length,chunks[-1][0]+chunks[-1][1])):
        raise ValueError("logical header extent")
    blocks=Counter();profiles=Counter()
    for u,us,c,cs in chunks:
        f.seek(c);chunk=f.read(16)
        if len(chunk)!=16:raise ValueError("chunk header")
        cm,bs,bc,bu=struct.unpack("<4I",chunk)
        if cm!=MAGIC or bs not in BLOCKS or bu!=us:raise ValueError("chunk header shape")
        rows=(bu+bs-1)//bs
        if not 1<=rows<=MAX_ROWS or rows*8+16+bc!=cs:raise ValueError("chunk extent")
        table=f.read(rows*8)
        if len(table)!=rows*8:raise ValueError("chunk rows")
        block_rows=list(struct.iter_unpack("<II",table))
        if sum(x[0] for x in block_rows)!=bc or sum(x[1] for x in block_rows)!=bu:
            raise ValueError("chunk totals")
        if any(p==0 or p>bs+4096 or raw!=min(bs,bu-i*bs) for i,(p,raw) in enumerate(block_rows)):
            raise ValueError("chunk block extent")
        profiles[str(bs)]+=1
        k=c+16+rows*8
        for packed,raw in block_rows:
            if packed==raw:blocks["stored"]+=1
            else:
                f.seek(k)
                prefix=f.read(min(2,packed))
                if len(prefix)!=min(2,packed):raise ValueError("chunk prefix")
                blocks["type6-hint" if prefix in (b"\x8c\x06",b"\xcc\x06") else "other-prefix"]+=1
            k+=packed
    return flags,count,h>length,profiles,blocks

def summary_shape(f,length):
    """Recognise the known summary layout; shape is not parse qualification."""
    f.seek(0)
    b=f.read(4096)
    if len(b)<16:return "summary-truncated",None
    magic,v,h,units=struct.unpack_from("<IIIi",b)
    if magic!=MAGIC or v!=845|(120<<16):return "other-dialect",None
    n=abs(units);width=2 if units<0 else 1;q=16+n*width
    if not 0<n<=1024 or q+48>len(b):return "bad-folder",None
    flags,nn,no,ne,eo,ni,io,dep,guid,ig,eg,thumb=struct.unpack_from("<12i",b,q)
    if h<32 or h>length:return "header-extent",None
    reasons=[]
    if not (0<nn<=100000 and 0<ni<=10000 and 0<ne<=200000):reasons.append("counts")
    if not (q+48<=no<io<eo<dep<=h and guid==h and ig==0 and eg==0 and thumb==0):reasons.append("layout")
    if not (io+28*ni==eo and eo+68*ne<=dep and dep+4*ne==h):reasons.append("extent")
    if h>16*1024*1024:reasons.append("cap")
    return "+".join(reasons) or "shape-compatible",(h,nn,ni,ne) if not reasons else None

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("manifest",type=Path);p.add_argument("workshop",type=Path);p.add_argument("config",type=Path);p.add_argument("--strict-reader",type=Path)
    a=p.parse_args();manifest=json.loads(a.manifest.read_text())
    if hashlib.sha256(a.config.read_bytes()).hexdigest()!=manifest["active_config_sha256"]:
        raise ValueError("active config changed; recensus first")
    records=[x for x in manifest["records"] if x["enabled"]]
    if len(records)!=len(manifest["active_order"]) or manifest["unresolved_active"] or manifest["duplicate_active"] or manifest["ambiguous_manifest_names"]:
        raise ValueError("ambiguous active profile")
    counts=Counter();size_by_profile=Counter();row_count=Counter();raw_bytes=Counter();actual=Counter()
    shape=Counter();qualified=Counter();internal_files=Counter();internal_counts=Counter();internal_blocks=Counter();internal_profiles=Counter();internal_short=Counter();internal_rejections=Counter()
    if a.strict_reader:
        from qualify_wotc_metadata import isolate
        reader=a.strict_reader.resolve(strict=True)
        workshop=a.workshop.resolve(strict=True)
    for record in records:
        ident=record["id"]
        if not ident.isdecimal():raise ValueError("invalid mod identity")
        root=a.workshop/ident
        if not root.is_dir() or root.is_symlink():raise ValueError("missing or redirected mod")
        seen=Counter()
        for base,dirs,files in os.walk(root,followlinks=False):
            for name in sorted(files):
                path=Path(base)/name
                ext=path.suffix.casefold()
                if ext not in EXTENSIONS or path.is_symlink() or not path.is_file():continue
                with path.open("rb") as f:
                    st=os.fstat(f.fileno())
                    profile,rows,raw=classify(f,st.st_size)
                    try:
                        internal=internal_chunks(f,st.st_size)
                    except ValueError as e:
                        internal_rejections[str(e)]+=1
                    else:
                        if internal is not None:
                            flag,chunks,short,profiles,blocks=internal
                            key=str(flag)
                            internal_files[key]+=1
                            internal_counts[key]+=chunks
                            internal_short[key]+=int(short)
                            internal_profiles.update({key+"/"+k:v for k,v in profiles.items()})
                            internal_blocks.update({key+"/"+k:v for k,v in blocks.items()})
                    if profile=="plain-845/120":
                        category,descriptor=summary_shape(f,st.st_size)
                        shape[category]+=1
                        if a.strict_reader and descriptor:
                            h,nn,ni,ne=descriptor
                            f.seek(0);header=f.read(h)
                            try:
                                if len(header)!=h:raise ValueError("header read")
                                result=json.loads(isolate(reader,st.st_size,header,workshop,30))
                                if (result["names"],result["imports"],result["exports"])!=(nn,ni,ne) or result["indexedCandidates"]!=ni+ne:
                                    raise ValueError("strict metadata totals")
                            except (ValueError,KeyError):
                                qualified["rejectedFiles"]+=1
                            else:
                                qualified["passedFiles"]+=1
                                qualified["names"]+=nn;qualified["imports"]+=ni;qualified["exports"]+=ne
                                qualified["ranges"]+=result["ranges"];qualified["headerBytes"]+=h
                    after=os.fstat(f.fileno())
                    if (after.st_size,after.st_mtime_ns)!=(st.st_size,st.st_mtime_ns):raise ValueError("package changed during probe")
                seen[ext]+=1;counts[profile]+=1;size_by_profile[profile]+=st.st_size
                row_count[profile]+=rows;raw_bytes[profile]+=raw
        expected={k:v for k,v in record["extensions"].items() if k in EXTENSIONS}
        if dict(seen)!=expected:raise ValueError("package count changed; recensus first")
        actual.update(seen)
    print(json.dumps({"enabledMods":len(records),"packages":sum(actual.values()),"extensions":dict(actual),
        "plain845120SummaryShapes":dict(shape),"strictMetadataQualification":dict(qualified),
        "internalCompression":{"filesByFlags":dict(internal_files),"chunksByFlags":dict(internal_counts),
            "logicalHeaderLargerThanPhysicalFile":dict(internal_short),"chunkBlockSizes":dict(internal_profiles),
            "blockPrefixHints":dict(internal_blocks),"rejections":dict(internal_rejections)},
        "profiles":{k:{"files":v,"storedBytes":size_by_profile[k],"wrapperRows":row_count[k],"declaredRawBytes":raw_bytes[k]} for k,v in sorted(counts.items())}},indent=2))
if __name__=="__main__":main()
