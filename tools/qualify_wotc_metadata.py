#!/usr/bin/env python3
"""Private metadata qualification: stream exact pinned wrapper blocks into
an isolated separately licensed decoder and native header parser. No raw files."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import subprocess

MAGIC = 0x9E2A83C1
BLOCK = 2 * 1024**2
CAP = 16 * 1024**2
# Known input/output digests from independently validated local reference probe.
EXPECTED = {
    "core": ("1ac19f95547887139dcfecdfa0366dc15b60bf9759ebe0c72c51a2c7a98d0183",
             "f28218979f3989290128d2cf5d682aa96115229085575c195378f6a19e4af3a5", 242645, 866, 18, 1615),
    "engine": ("bc5485e6e3fa12770ab6115fdabc0276e06cdd22f0bbaa74edccb54ccdd394bd",
               "1ac68eef3488ad457d0734acefd9ffab30721f80df0483c6a2598b6b4ca301bb", 5053438, 18678, 170, 28384),
    "xcomgame": ("3b3bb8f16206aca93fef616ab67d958c7fffd5ba84ced344f368f3fab987acac",
                 "88d799c0b22ade05a07c841ac45955cd4425d1346c857ccf1b82a98e42eec1ee", 48342436, 86732, 2377, 168834),
}

def check(ok, reason):
    if not ok:
        raise ValueError(reason)

def isolate(exe, count, data, package_root, timeout):
    # Additional process restriction: the native tools read only the pipe.
    # No writes, network, original assets or home directory reads.
    root = json.dumps(str(package_root))
    home = json.dumps(str(Path.home()))
    profile = '(version 1)(allow default)(deny network*)(deny file-write*)' + \
              f'(deny file-read* (subpath {root}) (subpath {home}) (subpath "/Volumes/Media"))'
    result = subprocess.run(["/usr/bin/sandbox-exec", "-p", profile, str(exe), str(count)],
                            input=data, capture_output=True, timeout=timeout, env={"PATH":"/usr/bin:/bin"})
    check(result.returncode == 0, f"{exe.name} failed: {result.returncode}")
    return result.stdout

def verified_header(root, decoder, n, expect):
    expected_src, expected_raw, extent, names, imports, exports = expect
    p = root / (n + ".upk")
    check(p.is_file() and not p.is_symlink(), "missing or redirected package")
    check(p.stat().st_size <= 64 * 1024**2, "wrapper input cap")
    with p.open("rb") as original:
        fingerprint = hashlib.file_digest(original, "sha256").hexdigest()
    check(fingerprint == expected_src, "original package fingerprint changed")
    source = hashlib.sha256()
    decoded_sha = hashlib.sha256()
    head = bytearray()
    total = 0
    with p.open("rb") as f:
        fixed = f.read(16)
        source.update(fixed)
        magic, bs, compressed, raw = struct.unpack("<4I", fixed)
        check(magic == MAGIC and bs == BLOCK and raw == extent, "wrapper identity")
        table = f.read(8*((raw+bs-1)//bs))
        source.update(table)
        rows = list(struct.iter_unpack("<II", table))
        check(len(rows) == (raw+bs-1)//bs and sum(c for c, _ in rows) == compressed
              and sum(u for _, u in rows) == raw, "wrapper totals")
        header_size = 0
        for i, (c, u) in enumerate(rows):
            check(0 < c <= bs+4096 and u == min(bs, raw-i*bs), "wrapper block")
            block = f.read(c)
            check(len(block) == c, "short block")
            source.update(block)
            decoded = isolate(decoder, u, block, root, 8) if c != u else block
            check(len(decoded) == u, "decoded size")
            if i == 0:
                magic, version, licensee, header_size = struct.unpack_from("<IHHI", decoded)
                check((magic, version, licensee) == (MAGIC,845,120) and 32 <= header_size <= min(CAP,raw), "inner header")
            head.extend(decoded[:max(0,header_size-len(head))])
            decoded_sha.update(decoded)
            total += len(decoded)
        check(total == raw and not f.read(1) and source.hexdigest() == expected_src
              and decoded_sha.hexdigest() == expected_raw and len(head) == header_size, "decoded fingerprint")
    return bytes(head), raw

def qualify(root, decoder, reader, n, expect):
    head, raw = verified_header(root, decoder, n, expect)
    _, _, _, names, imports, exports = expect
    metadata = json.loads(isolate(reader, raw, head, root, 30))
    check((metadata["names"], metadata["imports"], metadata["exports"], metadata["ranges"]) ==
          (names,imports,exports,exports), "metadata totals")
    check(metadata["indexedCandidates"] == imports+exports, "candidate count")
    return metadata

if __name__ == "__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("package_root", type=Path)
    parser.add_argument("qualified_decoder", type=Path)
    parser.add_argument("native_reader", type=Path)
    args=parser.parse_args()
    root=args.package_root.resolve(strict=True)
    for n, exp in EXPECTED.items():
        print(n,json.dumps(qualify(root,args.qualified_decoder.resolve(strict=True),
                                    args.native_reader.resolve(strict=True),n,exp)),flush=True)
    print("PASS: all three exact known WotC wrappers; raw headers not stored")
