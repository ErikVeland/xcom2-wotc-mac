#!/usr/bin/env python3
"""User-operated locally informed attach-only Instruments command, no standalone launch."""
from pathlib import Path
from stage_trials import ROOT,TRIAL,KINDS,EXE,EXE_HASH
from plan_capture import plan
import argparse,shlex,subprocess,shutil
def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('variant',choices=KINDS);p.add_argument('pid',type=int);p.add_argument('template',choices=('Game Performance','Metal System Trace','Game Performance Overview'));p.add_argument('phase',choices=('fixed-camera','camera-path','first-scene','warm-scene','menu-startup'));p.add_argument('run',type=int);p.add_argument('--seconds',type=int,default=30);p.add_argument('--record',action='store_true');a=p.parse_args()
    # Per-variant output dirs created in staging; never touch prior receipts.
    out=TRIAL/'FrameCaptures'/a.variant
    argv=plan(a.pid,a.template,a.seconds,a.phase,a.run,expected=TRIAL/a.variant/EXE,sha=EXE_HASH,out=out)
    print(shlex.join(argv))
    if not a.record:return
    if shutil.disk_usage('/').free<40*2**30 or shutil.disk_usage('/Volumes/Games').free<150*2**30:raise SystemExit('Disk floor.')
    if input('Attach to the verified user-started test game only? Type RECORD: ')!='RECORD':return
    assert argv==plan(a.pid,a.template,a.seconds,a.phase,a.run,expected=TRIAL/a.variant/EXE,sha=EXE_HASH,out=out)
    subprocess.run(argv,check=True)
if __name__=='__main__':main()
