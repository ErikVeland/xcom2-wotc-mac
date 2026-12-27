#!/usr/bin/env python3
"""Stage or run precisely one isolated earlier known working control. No automatic launch."""
import fcntl,hashlib,json,os,shutil,subprocess,sys,time
from pathlib import Path
from stage_trials import ROOT,OLD,TRIAL,DATA,INI,MODS,SAVE,EXE,INI_HASH,SAVE_HASH,sha,inventory,check_quiescent
from run_trial import ORIGINAL,ORIGINAL_SAVE,R,PREFLIGHT
SRC=OLD/'StringScanControl'
DEST=TRIAL/'RollbackControl'
SB=TRIAL/'RollbackControl.sb'
RECEIPT=TRIAL/'rollback-receipt.json'
EXPECTED='660f902509cb9ea8b2fe14b3b843ac8b46b59836828a139747016ea6d0b8a769'
MODHASH='73a1a881987978c2d36fd3a3fc25ab8dabde52a91f17f60e86e05858074eaefe'
def floor():
    if shutil.disk_usage('/').free<40*2**30 or shutil.disk_usage('/Volumes/Games').free<150*2**30:raise ValueError('Disk floor reached')
def critical(path,expected=EXPECTED):
    for p,h in ((path/EXE,expected),(path/INI,INI_HASH),(path/MODS,MODHASH),(path/SAVE,SAVE_HASH)):
        if sha(p)!=h:raise ValueError('Critical profile file hash mismatch')
    if (path/'XCOM2Data').resolve()!=ORIGINAL.parents[3]/'XCOM2Data':raise ValueError('Game data link changed')
    if sum(x.lower().startswith(b'activemods=') for x in (path/MODS).read_bytes().splitlines())!=221:raise ValueError('Mod count changed')
def manifest_hash(m):return hashlib.sha256(json.dumps(m,sort_keys=True,separators=(',',':')).encode()).hexdigest()
def stage():
    check_quiescent();floor();critical(SRC)
    if DEST.exists() or SB.exists() or RECEIPT.exists():raise ValueError('Rollback already exists; preserve evidence')
    with (OLD/'benchmark.lock').open('a') as lock:
        fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
        src=inventory(SRC);DEST.mkdir(mode=0o700);(DEST/'Tmp').mkdir(mode=0o700)
        for n in ('Home','XCOM 2 WotC.app','XCOM2Data'):
            subprocess.run(['/bin/cp','-cRP',str(SRC/n),str(DEST/n)],check=True)
        if inventory(DEST)!=src or inventory(SRC)!=src:raise ValueError('Clone identity mismatch')
        oldsb=OLD/'StringScanControl.sb'
        if sha(oldsb)!=R['variants']['StringScanControl']['sandbox_sha256']:raise ValueError('Original control sandbox changed')
        # All rules from the actual earlier control exactly retained; deny writes to
        # old source and other trial locations. Do not relax any original protection.
        denied=[OLD,ROOT/'source',ROOT/'receipts',TRIAL/'IsolationCanary',TRIAL/'Baseline',TRIAL/'OptionalLogos',TRIAL/'AOOff',TRIAL/'FrameCaptures']
        SB.write_text(oldsb.read_text()+'\n(deny file-write*\n'+''.join(f' (subpath "{p}")\n' for p in denied)+')\n')
        receipt={'state':'STAGED_NO_GAME_LAUNCH','source':str(SRC),'executable_sha256':EXPECTED,'config_sha256':INI_HASH,'mods_sha256':MODHASH,'save_sha256':SAVE_HASH,'active_mods':221,'source_sandbox_sha256':sha(oldsb),'sandbox_sha256':sha(SB),'manifest_sha256':manifest_hash(src),'manifest':src}
        RECEIPT.write_text(json.dumps(receipt,indent=2))
        print(json.dumps({k:v for k,v in receipt.items() if k!='manifest'},indent=2),flush=True)
def run(preflight):
    floor();critical(DEST);r=json.loads(RECEIPT.read_text())
    if DEST.resolve()!=DEST or any((DEST/x).is_symlink() for x in ('Home','Tmp')) or (DEST/'started.json').exists():raise ValueError('Unsafe or previously started rollback profile')
    if sha(SB)!=r['sandbox_sha256'] or sha(ORIGINAL)!=R['source_game_sha256'] or sha(ORIGINAL_SAVE)!=SAVE_HASH:raise ValueError('Original/sandbox identity changed')
    print('Checking rollback profile. Please wait for LAUNCH.',flush=True)
    got=inventory(DEST);expected=r['manifest']
    # Exact regular Finder directory-view metadata only; preserve mod symlink
    # aliases even if target basename is .DS_Store. Do not ignore new/missing paths.
    for k in ('Home/.DS_Store','Home/Library/.DS_Store','Home/Library/Application Support/.DS_Store','Home/Library/Application Support/Feral Interactive/.DS_Store','Home/Library/Application Support/Feral Interactive/XCOM 2 WotC/.DS_Store','Home/Library/Application Support/Feral Interactive/XCOM 2 WotC/VFS/.DS_Store','Home/Library/Application Support/Feral Interactive/XCOM 2 WotC/VFS/Local/.DS_Store','Home/Library/Application Support/Feral Interactive/XCOM 2 WotC/VFS/Local/my games/.DS_Store','Home/Library/Application Support/Feral Interactive/XCOM 2 WotC/VFS/Local/my games/XCOM2 War of the Chosen/.DS_Store','Home/Library/Application Support/Feral Interactive/XCOM 2 WotC/VFS/Local/mods_lowercase/.DS_Store'):
        a,b=expected.get(k),got.get(k)
        if a and b and set(a)==set(b)=={'sha256','mode'} and a['mode']==b['mode']:got[k]=a
    # Finder created exactly two additional directory-view stores while clone was
    # being viewed; both are regular 0644 Apple Bud1 files. These exact paths
    # are the only new files tolerated, and no mod alias is ignored.
    for k in (
        'Home/Library/Application Support/Feral Interactive/XCOM 2 WotC/VFS/Local/mods_lowercase/268500_lowered/.DS_Store',
        'Home/Library/Application Support/Feral Interactive/XCOM 2 WotC/VFS/Local/mods_lowercase/268500_lowered/621188090/src/xcomgame/.DS_Store',
    ):
        b=got.get(k)
        if k not in expected and b and set(b)=={'sha256','mode'} and b['mode']==0o644:
            with (DEST/k).open('rb') as f:
                if f.read(8)==bytes.fromhex('0000000142756431'):del got[k]
    if manifest_hash(got)!=r['manifest_sha256']:raise ValueError('Profile changed beyond Finder metadata')
    # Exactly same isolated-home variables, cwd and argv as original measured control,
    # with only the newly copied profile executable/home and sandbox paths substituted.
    env={k:v for k,v in os.environ.items() if not k.startswith('DYLD_')}
    env.update(HOME=str(DEST/'Home'),CFFIXED_USER_HOME=str(DEST/'Home'),TMPDIR=str(DEST/'Tmp')+'/')
    subprocess.run(['/usr/bin/sandbox-exec','-f',str(SB),'/usr/bin/python3','-B','-c',PREFLIGHT,str(TRIAL/'IsolationCanary')],env=env,check=True)
    if preflight:return
    check_quiescent()
    with (OLD/'benchmark.lock').open('a') as lock:
        fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB);check_quiescent()
        stamp=time.strftime('%Y%m%d-%H%M%S')
        with (DEST/'started.json').open('x') as f:json.dump({'variant':'RollbackControl','time':stamp,'save_sha256':SAVE_HASH},f)
        logfile=DEST/('rollback-'+stamp+'.log')
        print('LAUNCH',time.strftime('%H:%M:%S'),flush=True);start=time.monotonic()
        with logfile.open('xb') as log:
            proc=subprocess.Popen(['/usr/bin/sandbox-exec','-f',str(SB),str(DEST/EXE)],env=env,cwd=str(DEST),stdout=log,stderr=subprocess.STDOUT)
            print('PID',proc.pid,'private log',logfile,flush=True);status=proc.wait()
        print('Process exit',status,'after',round(time.monotonic()-start,2),'s',flush=True)
        if sha(ORIGINAL)!=R['source_game_sha256'] or sha(ORIGINAL_SAVE)!=SAVE_HASH or sha(DEST/SAVE)!=SAVE_HASH:raise ValueError('Benchmark/original identity changed')
        if status:raise SystemExit(status)
if __name__=='__main__':
    if sys.argv[1:]==['--stage']:stage()
    elif sys.argv[1:]==['--preflight']:run(True)
    elif not sys.argv[1:]:run(False)
    else:raise SystemExit('Unknown argument')
