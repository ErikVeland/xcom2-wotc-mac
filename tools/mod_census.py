#!/usr/bin/env python3
"""Read-only Steam/Feral mod inventory. No game asset contents are opened."""
import argparse, collections, hashlib, json, re, os
from pathlib import Path

def key(value): return value.casefold()
def read_ini(p):
    b=p.read_bytes()
    return b.decode("utf-16" if b[:2] in (b"\xff\xfe", b"\xfe\xff") else "utf-8-sig",errors="replace")
def inventory(workshop, config, mirror):
    active=re.findall(r"(?im)^ActiveMods\s*=\s*(.*?)\s*$",read_ini(config))
    enabled=collections.Counter(map(key,active)); records=[]; claims=collections.defaultdict(list)
    packages=collections.defaultdict(list); overrides=collections.defaultdict(list)
    for mod in sorted(workshop.iterdir(),key=lambda p:p.name):
        if not mod.is_dir() or mod.is_symlink() or not mod.name.isdigit():continue
        manifests=sorted(mod.glob("*.XComMod"))+sorted(mod.glob("*.xcommod"))
        manifests=list(dict.fromkeys(manifests))
        names=[m.stem for m in manifests]; matched=any(key(n) in enabled for n in names)
        for name in names: claims[key(name)].append(mod.name)
        counts=collections.Counter(); sizes=collections.Counter(); collisions=collections.defaultdict(list)
        for root,dirs,files in os.walk(mod,followlinks=False):
            for f in files:
                p=Path(root)/f
                if p.is_symlink(): continue
                rel=str(p.relative_to(mod)); ext=p.suffix.casefold()
                counts[ext]+=1; sizes[ext]+=p.stat().st_size
                collisions[key(rel)].append(rel)
                if matched and ext in (".upk",".u",".umap"):
                    packages[key(p.stem)].append((mod.name,rel))
                if matched and ext==".ini":
                    for line in read_ini(p).splitlines():
                        if line.lstrip().startswith(";"):continue
                        if re.match(r"\s*[+.-]?ModClassOverrides\s*=",line,re.I):
                            m=re.search(r'BaseGameClass\s*=\s*"?([^",)]+)',line,re.I)
                            if m: overrides[key(m.group(1).strip())].append((mod.name,rel,line.strip()))
        records.append(dict(id=mod.name,names=names,enabled=matched,file_count=sum(counts.values()),byte_count=sum(sizes.values()),extensions=dict(counts),casefold_collisions=[v for v in collisions.values() if len(v)>1]))
    def group(rs):
        return dict(mods=len(rs),files=sum(r["file_count"] for r in rs),bytes=sum(r["byte_count"] for r in rs))
    mirror_ids=set(); links=0; broken=0; nonlinks=0
    if mirror.is_dir():
        for d in mirror.iterdir():
            if d.is_dir() and d.name.isdigit():mirror_ids.add(d.name)
        for root,dirs,files in os.walk(mirror,followlinks=False):
            for f in files:
                p=Path(root)/f
                if p.is_symlink():links+=1; broken+=not p.exists()
                else:nonlinks+=1
    return dict(active_order=active,active_config_sha256=hashlib.sha256(config.read_bytes()).hexdigest(),
                installed=group(records),matched_enabled=group([r for r in records if r["enabled"]]),
                unresolved_active=[a for a in active if key(a) not in claims],
                duplicate_active=[k for k,n in enabled.items() if n>1],
                ambiguous_manifest_names={k:v for k,v in claims.items() if len(set(v))>1 and k in enabled},
                mirror=dict(mods=len(mirror_ids),symlinks=links,broken=broken,nonlinks=nonlinks),
                casefold_collision_mods=[r["id"] for r in records if r["casefold_collisions"]],
                duplicate_enabled_package_names={k:v for k,v in packages.items() if len(set(x[0] for x in v))>1},
                overlapping_class_override_candidates={k:v for k,v in overrides.items() if len(set(x[0] for x in v))>1},
                override_declarations=sum(map(len,overrides.values())),records=records)
if __name__=="__main__":
    home=Path.home()
    x=home/"Library/Application Support/Feral Interactive/XCOM 2 WotC/VFS/Local"
    p=argparse.ArgumentParser()
    p.add_argument("--workshop",type=Path,default=Path("/Volumes/Games/SteamLibrary/steamapps/workshop/content/268500"))
    p.add_argument("--config",type=Path,default=x/"my games/XCOM2 War of the Chosen/XComGame/Config/XComModOptions.ini")
    p.add_argument("--mirror",type=Path,default=x/"mods_lowercase/268500_lowered")
    p.add_argument("--output",type=Path)
    a=p.parse_args()
    r=inventory(a.workshop,a.config,a.mirror)
    if a.output:
        with a.output.open("x") as f:json.dump(r,f,indent=2)
    summary={k:v for k,v in r.items() if k not in ("records","active_order","duplicate_enabled_package_names","overlapping_class_override_candidates")}
    summary.update(active_entries=len(r["active_order"]),package_name_overlap_candidates=len(r["duplicate_enabled_package_names"]),class_override_overlap_candidates=len(r["overlapping_class_override_candidates"]))
    print(json.dumps(summary,indent=2))
