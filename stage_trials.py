#!/usr/bin/env python3
"""Create isolated, single-use EqualASCII profiles; never launch game."""
from pathlib import Path
import os, hashlib, json, shutil, subprocess, stat, fcntl
from config_candidates import transform
ROOT=Path(__file__).resolve().parent.parent
OLD=ROOT.parent/'PerformancePatch-20261227'
ORIG=OLD/'StringScanEqualASCII'
TRIAL=ROOT/'Trials'
DATA=Path('Home/Library/Application Support/Feral Interactive/XCOM 2 WotC/VFS/Local/my games/XCOM2 War of the Chosen/XComGame')
INI=DATA/'Config/XComEngine.ini'
MODS=DATA/'Config/XComModOptions.ini'
SAVE=DATA/'SaveData/save_AUTOSAVE- Campaign 46, Mission 30, Turn 2'
EXE=Path('XCOM 2 WotC.app/Contents/MacOS/XCOM 2 WotC')
EXE_HASH='35f780c42ebbfb6ee29ec8898c91b7a0c1e10c6a0c5e38ecc0cca2eed1bd8988'
INI_HASH='19c79cf816e221af5e56bba14b273151763dc75b3a0d4613d64b963905b73600'
SAVE_HASH='a87b5760bf9ebf5307386362f54ae134ea27527a6edd8963489c3e9c4e818a71'
KINDS={'Baseline':None,'OptionalLogos':'optional-logos','AOOff':'ao-off'}
def sha(p):
    if not p.is_file() or p.is_symlink():raise ValueError(f'not regular: {p}')
    h=hashlib.sha256()
    with p.open('rb') as f:
        for data in iter(lambda:f.read(1024*1024),b''):h.update(data)
    return h.hexdigest()
def inventory(base):
    result={}
    # Do not read through any game-data or mod symlink.
    for part in ('Home','XCOM 2 WotC.app','XCOM2Data'):
        start=base/part
        if start.is_symlink():
            result[part]={'link':os.readlink(start)}
            continue
        for d,dirs,files in os.walk(start,followlinks=False):
            for n in sorted(dirs+files):
                p=Path(d)/n; key=str(p.relative_to(base))
                if p.is_symlink():
                    result[key]={'link':os.readlink(p)}
                elif p.is_file():
                    result[key]={'sha256':sha(p),'mode':stat.S_IMODE(p.stat().st_mode)}
                elif p.is_dir():result[key]={'directory':True}
                else:raise ValueError('unexpected file type')
    return result
def check_quiescent():
    p=subprocess.run(['/usr/bin/pgrep','-x','XCOM 2 WotC'],capture_output=True)
    if p.returncode!=1:raise ValueError('game open or process list unavailable')
def main():
    check_quiescent()
    if ROOT.resolve()!=ROOT or TRIAL.exists():raise ValueError('trial already exists or path unsafe')
    if sha(ORIG/EXE)!=EXE_HASH or sha(ORIG/SAVE)!=SAVE_HASH or sha(ORIG/INI)!=INI_HASH:raise ValueError('measured source changed')
    if sum(x.lower().startswith(b'activemods=') for x in (ORIG/MODS).read_bytes().splitlines())!=221:raise ValueError('mod count differs')
    if shutil.disk_usage('/').free<40*2**30 or shutil.disk_usage('/Volumes/Games').free<150*2**30:raise ValueError('disk floor')
    with (OLD/'benchmark.lock').open('a') as lock:
        fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
        src=inventory(ORIG)
        TRIAL.mkdir(mode=0o700)
        canary=TRIAL/'IsolationCanary'; canary.write_text('protected\n')
        results={}
        for variant,kind in KINDS.items():
            dest=TRIAL/variant;dest.mkdir(mode=0o700);(dest/'Tmp').mkdir(mode=0o700)
            for n in ('Home','XCOM 2 WotC.app','XCOM2Data'):
                subprocess.run(['/bin/cp','-cRP',str(ORIG/n),str(dest/n)],check=True)
            edit=None
            if kind:
                data,edit=transform((dest/INI).read_bytes(),kind)
                (dest/INI).write_bytes(data)
            got=inventory(dest); expected=dict(src)
            if edit:expected[str(INI)]={**src[str(INI)],'sha256':edit['after_sha256']}
            if got!=expected:raise ValueError(f'{variant}: clone differs')
            # Preserve original sandbox deny rules, add all old profiles and scratch source
            # and every sibling (including canary). No additional security exception.
            oldsb=(OLD/'StringScanEqualASCII.sb').read_text()
            deny=[OLD,ROOT/'source',ROOT/'receipts',canary]+[TRIAL/x for x in KINDS if x!=variant]
            sb=TRIAL/f'{variant}.sb'
            sb.write_text(oldsb+'\n(deny file-write*\n'+''.join(f' (subpath "{p}")\n' for p in deny)+')\n')
            results[variant]={'executable_sha256':sha(dest/EXE),'save_sha256':sha(dest/SAVE),'ini_sha256':sha(dest/INI),'mods_sha256':sha(dest/MODS),'sandbox_sha256':sha(sb),'config_change':edit,'manifest_sha256':hashlib.sha256(json.dumps(got,sort_keys=True,separators=(',',':')).encode()).hexdigest()}
        if inventory(ORIG)!=src:raise ValueError('measured source changed during staging')
        receipt={'state':'STAGED_NO_GAME_LAUNCH','source':str(ORIG),'source_manifest':src,'variants':results,'active_mods':221,'link_count':sum('link' in x for x in src.values()),'save_sha256':SAVE_HASH}
        (TRIAL/'receipt.json').write_text(json.dumps(receipt,indent=2))
        print(json.dumps({k:v for k,v in receipt.items() if k!='source_manifest'},indent=2))
if __name__=='__main__':main()
