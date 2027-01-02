#!/usr/bin/env python3
"""Build the accelerator for the Intel game. Works on Linux or macOS with `pip install ziglang`.

  build.py OUT    writes accel.dylib, accel-test and receipt.json to OUT
"""
import hashlib, io, json, subprocess, sys, tarfile, tempfile, urllib.request
from pathlib import Path

HERE = Path(__file__).resolve().parent
URL = 'https://codeload.github.com/microsoft/mimalloc/tar.gz/refs/tags/v2.2.4'  # MIT licence, not vendored
SHA = '754a98de5e2912fddbeaf24830f982b4540992f1bab4a0a8796ee118e0752bda'


def main():
    out = Path(sys.argv[1]).resolve()
    out.mkdir(parents=True, exist_ok=True)
    blob = urllib.request.urlopen(URL).read()
    if hashlib.sha256(blob).hexdigest() != SHA:
        raise SystemExit('mimalloc archive does not match the pinned hash')
    with tempfile.TemporaryDirectory() as tmp:
        tarfile.open(fileobj=io.BytesIO(blob)).extractall(tmp, filter='data')
        mi = next(Path(tmp).iterdir())
        cc = [sys.executable, '-m', 'ziglang', 'cc', '-target', 'x86_64-macos.12.0', '-O2', '-fno-omit-frame-pointer', '-fno-sanitize=all', '-I', str(mi / 'include')]
        lib = [str(mi / 'src/static.c'), '-Wno-date-time']
        warn = ['-Wall', '-Wextra']
        subprocess.run(cc + warn + ['-fvisibility=hidden', '-dynamiclib', '-o', str(out / 'accel.dylib'), str(HERE / 'accel.c'), str(HERE / 'core.c')] + lib, check=True)
        subprocess.run(cc + warn + ['-o', str(out / 'accel-test'), str(HERE / 'test_core.c'), str(HERE / 'core.c')] + lib, check=True)
    receipt = {name: hashlib.sha256((out / name).read_bytes()).hexdigest() for name in ('accel.dylib', 'accel-test')}
    (out / 'receipt.json').write_text(json.dumps(receipt, indent=2) + '\n')
    print(json.dumps(receipt, indent=2))


if __name__ == '__main__':
    main()
