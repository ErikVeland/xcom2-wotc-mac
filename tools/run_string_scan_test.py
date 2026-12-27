#!/usr/bin/env python3
"""Private XCOM 2 string comparison diagnostic and exact candidate A/B. Launch only on explicit user action."""
from pathlib import Path
import fcntl, hashlib, json, os, subprocess, sys, time

ROOT = Path(__file__).resolve().parent
SOURCE = Path('/Volumes/Games/SteamLibrary/steamapps/common/XCOM 2/XCOM 2 WotC.app/Contents/MacOS/XCOM 2 WotC')
ORIGINAL = Path('/Users/veland/Library/Application Support/Feral Interactive/XCOM 2 WotC/VFS/Local/my games/XCOM2 War of the Chosen/XComGame')
DATA = Path('Home/Library/Application Support/Feral Interactive/XCOM 2 WotC/VFS/Local/my games/XCOM2 War of the Chosen/XComGame')
SAVE = Path('SaveData/save_AUTOSAVE- Campaign 46, Mission 30, Turn 2')
VARIANTS = ('StringFoldProbe','StringScanControl','StringScanEqualASCII')

def sha(path):
    if not path.is_file() or path.is_symlink():
        raise RuntimeError(f"Missing or symbolic file: {path.name}")
    h=hashlib.sha256()
    with path.open('rb') as f:
        for block in iter(lambda:f.read(1024*1024),b''):h.update(block)
    return h.hexdigest()

def main():
    variant = sys.argv[1] if len(sys.argv)>1 else ''
    if variant not in VARIANTS or any(a!='--preflight' for a in sys.argv[2:]):
        sys.exit('Choose one exact string-scan variant; optional --preflight only.')
    r = json.loads((ROOT/'string-scan-receipt.json').read_text())
    v=ROOT/variant
    exe=v/'XCOM 2 WotC.app/Contents/MacOS/XCOM 2 WotC'
    if v.is_symlink() or not v.is_dir() or (v/'Home').is_symlink() or (v/'Tmp').is_symlink():
        sys.exit('Private profile path changed; refusing to launch.')
    entry=r['variants'][variant]
    probe=Path(entry['dylib']) if entry.get('dylib') else None
    sb=ROOT/(variant+'.sb')
    if sha(SOURCE)!=r['source_game_sha256'] or sha(exe)!=entry['executable_sha256'] or (probe is not None and sha(probe)!=entry['dylib_sha256']) or sha(sb)!=entry['sandbox_sha256']:
        sys.exit('Pinned executable, sandbox or library identity changed; no launch.')
    if (v/'XCOM2Data').resolve()!=SOURCE.parents[3]/'XCOM2Data':
        sys.exit('Game data reference changed; no launch.')
    if sha(ORIGINAL/SAVE)!=r['save_sha256'] or sha(v/DATA/SAVE)!=r['save_sha256']:
        sys.exit('Target benchmark save changed; no launch. Preserve original data.')
    # No global environment changes, no inherited DYLD overrides.
    env={k:value for k,value in os.environ.items() if not k.startswith('DYLD_')}
    env.update(HOME=str(v/'Home'),CFFIXED_USER_HOME=str(v/'Home'),TMPDIR=str(v/'Tmp')+'/')
    preflight=r"""
import os,ctypes as c,pathlib,sys
foundation=c.CDLL('/System/Library/Frameworks/Foundation.framework/Foundation')
foundation.NSHomeDirectory.restype=c.c_void_p
objc=c.CDLL('/usr/lib/libobjc.A.dylib')
objc.sel_registerName.argtypes=[c.c_char_p];objc.sel_registerName.restype=c.c_void_p
msg=c.CFUNCTYPE(c.c_char_p,c.c_void_p,c.c_void_p)(('objc_msgSend',objc))
home=msg(foundation.NSHomeDirectory(),objc.sel_registerName(b'UTF8String')).decode()
assert home==os.environ['HOME']
canary=pathlib.Path(sys.argv[1]);before=canary.read_bytes()
try:canary.write_bytes(b'write should fail')
except PermissionError:pass
else:raise SystemExit('Isolation canary write succeeded; refusing')
assert canary.read_bytes()==before
allowed=pathlib.Path(os.environ['TMPDIR'])/'sandbox-preflight'
allowed.write_text('ok');allowed.unlink()
print('PASS: private Foundation home; protected write denied; private write permitted')
"""
    subprocess.run(['/usr/bin/sandbox-exec','-f',str(sb),'/usr/bin/python3','-B','-c',preflight,str(ROOT/'IsolationCanary')],env=env,check=True)
    if '--preflight' in sys.argv:return
    existing=subprocess.run(['/usr/bin/pgrep','-x','XCOM 2 WotC'],capture_output=True)
    if existing.returncode==0:sys.exit('Quit the other XCOM 2 game before starting the test.')
    if existing.returncode!=1:sys.exit('Could not prove other games are closed.')
    with (ROOT/'benchmark.lock').open('a') as lock:
        try:fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
        except BlockingIOError:sys.exit('Another benchmark is running.')
        print('Starting',variant, 'from',exe,flush=True)
        print('Fold diagnostic only; no change in original comparison results.' if probe else 'Experimental A/B: same original resource patch; only equal ASCII comparator differs in candidate.',flush=True)
        print('Load the same copied non-Ironman benchmark autosave; then quit normally.',flush=True)
        start=time.monotonic()
        logfile=v/('string-scan-'+time.strftime('%Y%m%d-%H%M%S')+'.log')
        command=['/usr/bin/sandbox-exec','-f',str(sb)]
        if probe:command.extend(['/usr/bin/env','DYLD_INSERT_LIBRARIES='+str(probe)])
        command.append(str(exe))
        with logfile.open('xb') as log:
            proc=subprocess.Popen(command,env=env,cwd=str(v),stdout=log,stderr=subprocess.STDOUT)
            print('PID',proc.pid,'private log',logfile,flush=True)
            status=proc.wait()
        lines=[]
        with logfile.open('r',encoding='utf-8',errors='replace') as f:
            lines=[line.rstrip() for line in f if line.startswith('XCOM_STRING_FOLD ')]
        for line in lines:print(line,flush=True)
        print('Process exit',status,'after',round(time.monotonic()-start,2),'s; inspect engine log for phase timings, not only total wall time.',flush=True)
        if sha(SOURCE)!=r['source_game_sha256'] or sha(ORIGINAL/SAVE)!=r['save_sha256']:
            sys.exit('Original benchmark identity changed externally; stop.')
        if sha(v/DATA/SAVE)!=r['save_sha256']:
            sys.exit('Copied benchmark save changed; no valid A/B.')
        if probe and (not any(line.startswith('XCOM_STRING_FOLD active ') for line in lines) or not any(line.startswith('XCOM_STRING_FOLD complete first=') and not line.startswith('XCOM_STRING_FOLD complete first=0 ') for line in lines)):
            sys.exit('No verified fold diagnostic activation and nonzero completion summary; inconclusive.')
        if status:sys.exit(status)

if __name__=='__main__':main()
