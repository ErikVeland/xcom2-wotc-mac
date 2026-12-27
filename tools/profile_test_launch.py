#!/usr/bin/env python3
"""Opt-in, non-invasive stack snapshots of ONLY the exact isolated test child.
Never launches the original install, modifies configs/saves, or uses sudo.
Trace runs are diagnostic and not uninstrumented performance benchmarks.
"""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import threading
import time

PID_LINE = re.compile(r"^PID ([1-9][0-9]*) log (.+)$")
SCHEDULE = (8, 25, 45, 65, 85, 105, 125, 145, 165, 185, 210)

def matches_child(raw, parent_pid, executable):
    """Require both the exact direct parent and exact executable path."""
    bits = raw.strip().split(maxsplit=1)
    return len(bits) == 2 and bits[0] == str(parent_pid) and bits[1] == str(executable)

def child_identity(pid, parent_pid, executable):
    p = subprocess.run(['/bin/ps', '-ww', '-p', str(pid), '-o', 'ppid=,comm='],
                       text=True, capture_output=True)
    return p.returncode == 0 and matches_child(p.stdout, parent_pid, executable)

def capture(pid, parent_pid, exe, folder, stop, schedule=SCHEDULE):
    t0 = time.monotonic()
    index = folder / 'profiles.jsonl'
    with index.open('x', encoding='utf-8') as out:
        for at in schedule:
            if stop.wait(max(0.0, t0 + at - time.monotonic())):
                break
            if not child_identity(pid, parent_pid, exe):
                out.write(json.dumps({'at':at,'state':'identity-unverified-or-exited'})+'\n')
                out.flush()
                break
            target = folder / f'sample-{at:03d}s.txt'
            started = time.monotonic()-t0
            try:
                p = subprocess.run(['/usr/bin/sample',str(pid),'2','10','-file',str(target)],
                                   timeout=12, capture_output=True, text=True)
                state = 'captured' if p.returncode == 0 and target.is_file() and target.stat().st_size else 'unavailable'
                row = {'at':at,'observedSeconds':round(started,3),'state':state,
                       'exitCode':p.returncode,'report':target.name if state=='captured' else None}
            except subprocess.TimeoutExpired:
                row = {'at':at,'observedSeconds':round(started,3),'state':'timeout'}
            out.write(json.dumps(row)+'\n');out.flush()
            if row['state']=='unavailable':
                break  # no repeated attempts to bypass a missing permission

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('root',type=Path)
    p.add_argument('variant',choices=['Baseline','Patched','Allocator'])
    a=p.parse_args()
    root=a.root.resolve(strict=True)
    if root.name!='PerformancePatch-20261227' or not (root/'receipt.json').is_file():
        raise SystemExit('Expected the existing isolated test directory')
    v=root/a.variant
    exe=v/'XCOM 2 WotC.app/Contents/MacOS/XCOM 2 WotC'
    runner=root/('run_allocator_test.py' if a.variant=='Allocator' else 'run_test.py')
    if not exe.is_file() or exe.is_symlink() or not runner.is_file():
        raise SystemExit('Isolated test path unavailable')
    os.umask(0o077)
    dest=root/'Profiles'/f'{a.variant}-{time.strftime("%Y%m%d-%H%M%S")}'
    dest.mkdir(mode=0o700,parents=True,exist_ok=False)
    print('Diagnostic log:',dest,flush=True)
    print('Use the copied save as usual. Samples are not an FPS/timing comparison.',flush=True)
    stop=threading.Event()
    child=None
    with subprocess.Popen(['/usr/bin/python3','-B',str(runner),a.variant],
                          stdout=subprocess.PIPE,stderr=subprocess.STDOUT,
                          encoding='utf-8',errors='replace',bufsize=1) as proc:
        assert proc.stdout
        try:
            with (dest/'launcher.log').open('x',encoding='utf-8') as log:
                for line in proc.stdout:
                    log.write(line);log.flush();print(line,end='',flush=True)
                    match=PID_LINE.fullmatch(line.rstrip('\n'))
                    if match and child is None:
                        pid=int(match.group(1)); path=Path(match.group(2))
                        if path.parent!=v or not path.name.startswith('run-') or path.suffix!='.log':
                            continue
                        child=threading.Thread(target=capture,args=(pid,proc.pid,exe,dest,stop),
                                               daemon=True)
                        child.start()
            return proc.wait()
        finally:
            stop.set()
            if child: child.join(timeout=13)
if __name__ == '__main__': raise SystemExit(main())
