#!/usr/bin/env python3
"""Private test-only external codec qualification. Never links codec in reader.
The separate x86 LZO probe and ARM Kraken probe must be supplied locally."""
import collections,hashlib,json,pathlib,subprocess,sys
from qualify_chunk_map import oracle
manifest,workshop,config,reader,lzo,kraken=map(pathlib.Path,sys.argv[1:])
x=json.loads(manifest.read_text())
assert hashlib.sha256(config.read_bytes()).hexdigest()==x["active_config_sha256"]
assert not any(x[k] for k in ("unresolved_active","duplicate_active","ambiguous_manifest_names"))
profile='(version 1)(allow default)(deny network*)(deny file-write*)(deny file-read* (subpath "/Users/veland") (subpath "/Volumes/Media") (subpath "/Volumes/Games/SteamLibrary"))'
count=collections.Counter(); chain=hashlib.sha256()
for record in x["records"]:
 if not record["enabled"]:continue
 root=workshop/record["id"]
 for p in sorted(root.rglob("*")):
  if p.suffix.lower() not in (".upk",".u",".umap") or p.is_symlink() or not p.is_file():continue
  result=oracle(p)
  if not result:continue
  header,rows,_=result;flags=header[0];pr=subprocess.Popen([str(reader),str(p)],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
  try:
   with p.open("rb") as f:
    for logical,physical,raw,packed in rows:
     assert pr.stdout.readline().decode().split()==["D",str(flags),str(logical),str(physical),str(raw),str(packed)]
     content=pr.stdout.read(packed);f.seek(physical);assert content==f.read(packed)
     codec=lzo if flags==2 else kraken
     q=subprocess.run(["/usr/bin/sandbox-exec","-p",profile,str(codec),str(raw)],input=content,capture_output=True,timeout=8)
     if q.returncode or len(q.stdout)!=raw:
      count[(flags,"refused")]+=1
      pr.stdin.write(b"FAIL\n");pr.stdin.flush();break
     pr.stdin.write(b"OK\n"+q.stdout);pr.stdin.flush()
     digest=hashlib.sha256(q.stdout).hexdigest()
     assert pr.stdout.readline().decode().strip()=="H "+digest
     chain.update(bytes.fromhex(digest));count[(flags,"decoded")]+=1;count[(flags,"bytes")]+=raw
     count[(flags,"equal")]+=int(raw==packed)
    else:
     stats=pr.stdout.readline().decode().split()
     assert stats[:3]==["P",str(len(rows)),str(len(rows))]
     count[(flags,"packages")]+=1
   pr.stdin.close();rc=pr.wait(timeout=10)
   assert rc in (0,2)
  finally:
   if pr.poll() is None:pr.kill();pr.wait()
print(dict(sorted(count.items())))
print("decoded block SHA256 chain",chain.hexdigest())
