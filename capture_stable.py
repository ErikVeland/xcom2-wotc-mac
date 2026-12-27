"""Plan or user-confirm attach-only Instruments capture; no game launch."""
import argparse,shlex,subprocess,shutil
from plan_capture import plan
from rollback_shader_filter import TRIAL,EXE,EXPECTED
def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('variant',choices=('RollbackShaderFilter20ms','RollbackControl'));p.add_argument('pid',type=int);p.add_argument('template',choices=('Game Performance','Metal System Trace','Game Performance Overview'));p.add_argument('phase',choices=('fixed-camera','camera-path','first-scene','warm-scene','menu-startup'));p.add_argument('run',type=int);p.add_argument('--seconds',type=int,default=30);p.add_argument('--record',action='store_true');a=p.parse_args()
    if not (TRIAL/a.variant/'started.json').is_file():raise ValueError('Trial not started by user')
    out=TRIAL/'StableFrameCaptures'/a.variant
    argv=plan(a.pid,a.template,a.seconds,a.phase,a.run,expected=TRIAL/a.variant/EXE,sha=EXPECTED,out=out)
    print(shlex.join(argv))
    if not a.record:return
    if shutil.disk_usage('/').free<40*2**30 or shutil.disk_usage('/Volumes/Games').free<150*2**30:raise SystemExit('Disk floor.')
    if input('Attach to exact user-started stable trial only? Type RECORD: ')!='RECORD':return
    assert argv==plan(a.pid,a.template,a.seconds,a.phase,a.run,expected=TRIAL/a.variant/EXE,sha=EXPECTED,out=out)
    subprocess.run(argv,check=True)
if __name__=='__main__':main()
