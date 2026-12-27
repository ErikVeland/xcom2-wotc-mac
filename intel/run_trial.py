#!/usr/bin/env python3
"""User-operated, single-use private EqualASCII trial. --preflight never starts game."""
import fcntl,json,os,subprocess,sys,time,shutil
from stage_trials import ROOT,OLD,TRIAL,EXE,SAVE,INI,MODS,KINDS,DATA,sha,inventory,check_quiescent
import hashlib
from pathlib import Path
ORIGINAL=Path('/Volumes/Games/SteamLibrary/steamapps/common/XCOM 2/XCOM 2 WotC.app/Contents/MacOS/XCOM 2 WotC')
ORIGINAL_SAVE=Path('/Users/veland/Library/Application Support/Feral Interactive/XCOM 2 WotC/VFS/Local/my games/XCOM2 War of the Chosen/XComGame/SaveData/save_AUTOSAVE- Campaign 46, Mission 30, Turn 2')
R=json.loads((OLD/'string-scan-receipt.json').read_text())
PREFLIGHT=r"""
import os,ctypes as c,pathlib,sys
foundation=c.CDLL('/System/Library/Frameworks/Foundation.framework/Foundation')
foundation.NSHomeDirectory.restype=c.c_void_p
objc=c.CDLL('/usr/lib/libobjc.A.dylib')
objc.sel_registerName.argtypes=[c.c_char_p];objc.sel_registerName.restype=c.c_void_p
msg=c.CFUNCTYPE(c.c_char_p,c.c_void_p,c.c_void_p)(('objc_msgSend',objc))
assert msg(foundation.NSHomeDirectory(),objc.sel_registerName(b'UTF8String')).decode()==os.environ['HOME']
canary=pathlib.Path(sys.argv[1]);before=canary.read_bytes()
try:canary.write_bytes(b'write should fail')
except PermissionError:pass
else:raise SystemExit('Isolation canary write succeeded')
assert before==canary.read_bytes()
allowed=pathlib.Path(os.environ['TMPDIR'])/'sandbox-preflight'
allowed.write_text('ok');allowed.unlink()
print('PASS: private Foundation home; protected canary write denied; private write permitted')
"""
def main():
    if len(sys.argv) not in (2,3) or sys.argv[1] not in KINDS or (len(sys.argv)==3 and sys.argv[2]!='--preflight'):raise SystemExit('Invalid trial.')
    variant=sys.argv[1];p=TRIAL/variant; sb=TRIAL/(variant+'.sb'); r=json.loads((TRIAL/'receipt.json').read_text()); e=r['variants'][variant]
    if p.resolve()!=p or any((p/x).is_symlink() for x in ('Home','Tmp')) or p.parent!=TRIAL:raise SystemExit('Unsafe profile')
    if (p/'started.json').exists():raise SystemExit('Single-use profile already started; retain receipts and make a fresh clone for repeat.')
    print(f"Checking {variant} test profile. Please wait for LAUNCH.",flush=True)
    current=inventory(p)
    expected=dict(r['source_manifest'])
    expected[str(INI)]={**expected[str(INI)],'sha256':e['ini_sha256']}
    # Finder may rewrite its existing directory-view metadata merely when opening
    # the trial tree. Permit byte drift ONLY in the ten observed, regular Home
    # .DS_Store entries at known paths, with identical type/mode. No broad glob,
    # no extra/missing paths, no symlink exemption, no other differing content.
    finder_paths={
        'Home/.DS_Store',
        'Home/Library/.DS_Store',
        'Home/Library/Application Support/.DS_Store',
        'Home/Library/Application Support/Feral Interactive/.DS_Store',
        'Home/Library/Application Support/Feral Interactive/XCOM 2 WotC/.DS_Store',
        'Home/Library/Application Support/Feral Interactive/XCOM 2 WotC/VFS/.DS_Store',
        'Home/Library/Application Support/Feral Interactive/XCOM 2 WotC/VFS/Local/.DS_Store',
        'Home/Library/Application Support/Feral Interactive/XCOM 2 WotC/VFS/Local/my games/.DS_Store',
        'Home/Library/Application Support/Feral Interactive/XCOM 2 WotC/VFS/Local/my games/XCOM2 War of the Chosen/.DS_Store',
        'Home/Library/Application Support/Feral Interactive/XCOM 2 WotC/VFS/Local/mods_lowercase/.DS_Store',
    }
    changed=[]
    for k in finder_paths:
        a,b=expected.get(k),current.get(k)
        if a!=b and a and b and set(a)==set(b)=={'sha256','mode'} and a['mode']==b['mode']:
            current[k]=a
            changed.append(k)
    if hashlib.sha256(json.dumps(current,sort_keys=True,separators=(',',':')).encode()).hexdigest()!=e['manifest_sha256']:raise SystemExit('Profile changed beyond expected Finder view metadata; do not run')
    print(f'Profile verified; ignored {len(changed)} regular Finder metadata changes only.',flush=True)
    for path,key in ((p/EXE,'executable_sha256'),(p/SAVE,'save_sha256'),(p/INI,'ini_sha256'),(p/MODS,'mods_sha256'),(sb,'sandbox_sha256')):
        if sha(path)!=e[key]:raise SystemExit('Pinned identity changed')
    if sha(ORIGINAL)!=R['source_game_sha256'] or sha(ORIGINAL_SAVE)!=e['save_sha256']:raise SystemExit('Original executable or selected save changed; no trial.')
    if shutil.disk_usage('/').free<40*2**30 or shutil.disk_usage('/Volumes/Games').free<150*2**30:raise SystemExit('Disk floor.')
    env={k:v for k,v in os.environ.items() if not k.startswith('DYLD_')}
    env.update(HOME=str(p/'Home'),CFFIXED_USER_HOME=str(p/'Home'),TMPDIR=str(p/'Tmp')+'/')
    subprocess.run(['/usr/bin/sandbox-exec','-f',str(sb),'/usr/bin/python3','-B','-c',PREFLIGHT,str(TRIAL/'IsolationCanary')],env=env,check=True)
    if len(sys.argv)==3:return
    check_quiescent()
    with (OLD/'benchmark.lock').open('a') as lock:
        fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB);check_quiescent()
        print('Start stopwatch at LAUNCH. Stop when menu first accepts input; record seconds separately. Do not skip legal screen.',flush=True)
        stamp=time.strftime('%Y%m%d-%H%M%S');log=p/f'game-{stamp}.log'
        with (p/'started.json').open('x') as f:json.dump({'variant':variant,'time':stamp,'source_save_sha256':e['save_sha256']},f)
        start=time.monotonic()
        with log.open('xb') as f:
            print('LAUNCH',time.strftime('%H:%M:%S'),flush=True)
            proc=subprocess.Popen(['/usr/bin/sandbox-exec','-f',str(sb),str(p/EXE)],cwd=str(p),env=env,stdout=f,stderr=subprocess.STDOUT)
            print('PID',proc.pid,'log',log,flush=True)
            status=proc.wait()
        print('Exit',status,'total process duration',round(time.monotonic()-start,2),'s (not menu timing)',flush=True)
        if sha(p/SAVE)!=e['save_sha256'] or sha(ORIGINAL_SAVE)!=e['save_sha256']:raise SystemExit('Save identity changed; trial invalid.')
        if status:raise SystemExit(status)
if __name__=='__main__':main()
