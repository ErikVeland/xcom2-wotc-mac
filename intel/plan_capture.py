#!/usr/bin/env python3
"""Plan only: construct a guarded, attach-only xctrace command for the existing tested clone."""
from pathlib import Path
import argparse,ctypes,hashlib,json,shlex
ROOT=Path('/Volumes/Games/BuildScratch/XCOM2/PerformancePatch-20261227')
EXPECTED=ROOT/'StringScanEqualASCII'/'XCOM 2 WotC.app'/'Contents'/'MacOS'/'XCOM 2 WotC'
SHA='35f780c42ebbfb6ee29ec8898c91b7a0c1e10c6a0c5e38ecc0cca2eed1bd8988'
OUT=Path('/Volumes/Games/BuildScratch/XCOM2/IntelRenderLaunch-20261227/receipts')
TEMPLATES={'Game Performance Overview','Game Performance','Metal System Trace','Time Profiler'}
LABELS={'fixed-camera','camera-path','first-scene','warm-scene','menu-startup'}

def process_path(pid):
    if pid<=1:raise ValueError('PID must identify the user-started test process')
    lib=ctypes.CDLL('/usr/lib/libproc.dylib',use_errno=True)
    p=lib.proc_pidpath;p.argtypes=[ctypes.c_int,ctypes.c_void_p,ctypes.c_uint32];p.restype=ctypes.c_int
    buf=ctypes.create_string_buffer(4096)
    n=p(pid,buf,len(buf))
    if n<=0:raise ValueError('cannot verify process path')
    return Path(buf.value.decode('utf8','strict'))

def checked_path(pid,expected=EXPECTED,sha=SHA,pid_lookup=process_path):
    actual=pid_lookup(pid)
    # Require exact full path on the approved clone, not name matching or suffix matching.
    if actual!=expected or actual.resolve(strict=True)!=expected:raise ValueError('not exact isolated EqualASCII executable')
    if expected.is_symlink() or not expected.is_file():raise ValueError('not regular executable')
    h=hashlib.sha256()
    with expected.open('rb') as f:
        for chunk in iter(lambda:f.read(1<<20),b''):h.update(chunk)
    if h.hexdigest()!=sha:raise ValueError('unexpected executable digest')
    return actual

def plan(pid,template,seconds,label,run,expected=EXPECTED,sha=SHA,out=OUT,pid_lookup=process_path):
    if template not in TEMPLATES or label not in LABELS or not 10<=seconds<=60 or not 1<=run<=99:
        raise ValueError('invalid template, phase label, duration or run number')
    checked_path(pid,expected,sha,pid_lookup)
    if out.is_symlink() or out.resolve(strict=True)!=out or not out.is_dir():raise ValueError('invalid receipt directory')
    dest=out/f'EqualASCII-{label}-{run:02d}-{template.replace(" ","-")}.trace'
    if dest.exists() or dest.is_symlink():raise ValueError('output already exists')
    # This function plans, never invokes subprocess or attaches. Caller independently
    # revalidates PID identity immediately before execution and obtains permission.
    return ['/usr/bin/xcrun','xctrace','record','--template',template,'--attach',str(pid),'--time-limit',f'{seconds}s','--output',str(dest)]

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('pid',type=int);ap.add_argument('template',choices=sorted(TEMPLATES));ap.add_argument('seconds',type=int)
    ap.add_argument('label',choices=sorted(LABELS));ap.add_argument('run',type=int)
    a=ap.parse_args()
    argv=plan(a.pid,a.template,a.seconds,a.label,a.run)
    print(json.dumps({'state':'PLANNED_ONLY_NO_RECORDING','argv':argv,'shell_display':shlex.join(argv),'note':'User authorization and immediate PID revalidation required; keep trace local. Do not add launch, all-processes or no-prompt.'},indent=2))
if __name__=='__main__':main()
