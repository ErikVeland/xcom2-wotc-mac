#!/usr/bin/env python3
"""Read-only UE3 fully wrapped package framing probe; never expand or extract."""
import argparse
import json
import struct
from pathlib import Path

MAGIC = 0x9E2A83C1
MAX_BLOCK = 16 * 1024 * 1024
MAX_BLOCKS = 65536
MAX_RAW = 8 * 1024**3

def inspect(path: Path) -> dict:
    size = path.stat().st_size
    with path.open("rb") as file:
        data = file.read(16)
        if len(data) != 16:
            raise ValueError("truncated wrapper")
        tag, block, compressed, raw = struct.unpack("<4I", data)
        if tag != MAGIC or not 0 < block <= MAX_BLOCK or not 0 < raw <= MAX_RAW:
            raise ValueError("unsupported wrapper header")
        count = (raw + block - 1) // block
        if count > MAX_BLOCKS or 16 + count * 8 > size:
            raise ValueError("invalid block count")
        table = file.read(count * 8)
        if len(table) != 8 * count:
            raise ValueError("truncated block table")
        lengths = list(struct.iter_unpack("<II", table))
        if sum(c for c, _ in lengths) != compressed or sum(u for _, u in lengths) != raw:
            raise ValueError("inconsistent totals")
        if 16 + len(table) + compressed != size:
            raise ValueError("file size does not match wrapper")
        hints = {}
        for i, (c, u) in enumerate(lengths):
            if c == 0 or u != min(block, raw - i * block):
                raise ValueError("invalid block length")
            start = file.tell()
            prefix = file.read(min(2, c))
            if c == u:
                hint = "stored"
            elif len(prefix) == 2 and prefix[0] in (0x8C, 0xCC) and prefix[1] == 6:
                hint = "possible Oodle Kraken"
            elif len(prefix) == 2 and prefix[0] in (0x8C, 0xCC) and prefix[1] in (5,10,11,12):
                hint = "possible other Oodle"
            elif len(prefix) == 2 and prefix[0] & 15 == 8 and prefix[0] >> 4 <= 7 and int.from_bytes(prefix, "big") % 31 == 0:
                hint = "possible zlib"
            else:
                hint = "unknown"
            hints[hint] = hints.get(hint, 0) + 1
            file.seek(start + c)
        return {"name": path.name, "storedBytes": size, "declaredUncompressedBytes": raw,
                "blockSize": block, "blockCount": count, "codecHints": hints}

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("packages", nargs="+", type=Path)
    args = parser.parse_args()
    for path in args.packages:
        print(json.dumps(inspect(path), sort_keys=True))
