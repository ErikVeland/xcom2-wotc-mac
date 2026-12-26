#!/usr/bin/env python3
"""Build a standalone experimental copy of one verified Feral WotC executable.
No live install changes, no signing, no launch. Default is dry run."""
import argparse
import hashlib
import struct
from pathlib import Path

EXPECTED = "850bd43e4cc3b6ef88ecde7ab7e2d80e87023bf3485d8beedad97a65654f9ef3"
BASE = 0x100000000
CAVE = 0x100d13113
PADDING = bytes.fromhex("666666662e0f1f840000000000")
# System V AMD64 ABI: swap two existing 16-byte array headers, no allocation,
# no flags change, no stack frame, only caller-saved XMM0/XMM1 are touched.
SWAP = bytes.fromhex("0f10070f100e0f110f0f1106c3")
COPY = 0x1000a4450
CALLS = (0x100d13173, 0x100d131ae, 0x100d1329a, 0x100d132d6,
         0x100d1337e, 0x100d133b7)

def call_to(address, target):
    return b"\xe8" + struct.pack("<i", target - address - 5)

def patch(original):
    if hashlib.sha256(original).hexdigest() != EXPECTED:
        raise ValueError("Wrong original SHA-256; refusing to patch")
    if original[:4] != bytes.fromhex("cffaedfe"):
        raise ValueError("Not matching Mach-O")
    image = bytearray(original)
    def exact_replace(address, old, new):
        off = address - BASE
        if len(old) != len(new) or image[off:off + len(old)] != old:
            raise ValueError(f"Unexpected bytes at 0x{address:x}")
        image[off:off + len(old)] = new
    exact_replace(CAVE, PADDING, SWAP)
    for site in CALLS:
        exact_replace(site, call_to(site, COPY), call_to(site, CAVE))
    changed = [i for i, (o, p) in enumerate(zip(original, image)) if o != p]
    permitted = set(range(CAVE-BASE, CAVE-BASE+len(SWAP)))
    for site in CALLS:
        permitted.update(range(site-BASE+1, site-BASE+5))
    if not set(changed).issubset(permitted) or len(image) != len(original):
        raise ValueError("Unexpected diff")
    return bytes(image), len(changed)

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("original", type=Path)
    parser.add_argument("--output", type=Path, help="New standalone file only; cannot exist")
    args = parser.parse_args()
    original = args.original.read_bytes()
    modified, changed = patch(original)
    print("verified original:", EXPECTED)
    print("modified private candidate:", hashlib.sha256(modified).hexdigest())
    print("changed bytes:", changed, "length:", len(modified))
    if args.output:
        output = args.output.resolve()
        if ".app" in output.parts or output == args.original.resolve() or any(p.endswith(".app") for p in output.parts):
            raise ValueError("Refusing to write inside an app bundle or overwrite original")
        with output.open("xb") as f:
            f.write(modified)
        print("Candidate written; deliberately unsigned and non-executable:", output)
    else:
        print("Dry run: no files changed")
if __name__ == "__main__":
    main()
