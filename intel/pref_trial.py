#!/usr/bin/env python3
"""Clone the verified control profile, apply one preference variant, launch it isolated, record results.

Every run gets a fresh APFS clone under Trials/, so runs can be repeated and never share state.
The installed game, its saves and the older profiles are read-only to the launched process.

  pref_trial.py VARIANT              clone, verify and launch
  pref_trial.py VARIANT --preflight  clone and verify only
  pref_trial.py --capture            attach a 30 second Instruments trace to the running trial
  pref_trial.py --report             table of all finished runs
"""
import argparse
import fcntl
import json
import os
import re
import shutil
import sqlite3
import subprocess
import time
from pathlib import Path

from pref_transform import PREF_SHA, VARIANTS, transform, values
from stage_trials import DATA, EXE, INI, INI_HASH, MODS, OLD, ROOT, SAVE, SAVE_HASH, TRIAL, check_quiescent, inventory, sha

FERAL = Path('Home/Library/Application Support/Feral Interactive/XCOM 2 WotC')
PREF = FERAL / 'Preferences Data'
WARMER = FERAL / 'F3DWarmer.db'
SRC = OLD / 'StringScanControl'
RENDER = ROOT.parent / 'IntelRenderLaunch-20261227'
EXPECTED = '660f902509cb9ea8b2fe14b3b843ac8b46b59836828a139747016ea6d0b8a769'
MODHASH = '73a1a881987978c2d36fd3a3fc25ab8dabde52a91f17f60e86e05858074eaefe'
PARTS = ('Home', 'XCOM 2 WotC.app', 'XCOM2Data')
MARKERS = {
    'saves_checked_s': re.compile(r'\[(\d+\.\d+)\].*OnlineEventMgr waited'),
    'tactical_map_s': re.compile(r'XCom_Maps: , \S+, , (\d+\.\d+)'),
    'loading_movie_s': re.compile(r'LOADING MOVIE TIME: (\d+\.\d+) sec'),
}


def disk_floor():
    if shutil.disk_usage('/').free < 40 * 2**30 or shutil.disk_usage('/Volumes/Games').free < 150 * 2**30:
        raise SystemExit('Not enough free disk space (needs 40 GB internal, 150 GB on Games).')


def without_finder(manifest):
    """Finder rewrites its own folder-view files. Mod aliases are links, so they are still compared."""
    return {k: v for k, v in manifest.items() if not (k.rsplit('/', 1)[-1] == '.DS_Store' and 'link' not in v)}


def next_run(variant):
    TRIAL.mkdir(mode=0o700, exist_ok=True)
    taken = [int(p.name.rsplit('-', 1)[1]) for p in TRIAL.glob(f'{variant}-[0-9][0-9]')]
    return TRIAL / f'{variant}-{max(taken, default=0) + 1:02d}'


def stage(variant):
    disk_floor()
    for path, want in ((EXE, EXPECTED), (INI, INI_HASH), (PREF, PREF_SHA), (MODS, MODHASH), (SAVE, SAVE_HASH)):
        if sha(SRC / path) != want:
            raise SystemExit(f'Control profile changed: {path.name}')
    verified = json.loads((RENDER / 'Trials/rollback-receipt.json').read_text())['manifest']
    if without_finder(inventory(SRC)) != without_finder(verified):
        raise SystemExit('Control profile differs from the snapshot of the last good run.')
    dest = next_run(variant)
    dest.mkdir(mode=0o700)
    (dest / 'Tmp').mkdir(mode=0o700)
    for part in PARTS:
        subprocess.run(['/bin/cp', '-cRP', str(SRC / part), str(dest / part)], check=True)
    data, edits = transform((dest / PREF).read_bytes(), variant)
    (dest / PREF).write_bytes(data)
    want = without_finder(verified)
    want[str(PREF)] = {**want[str(PREF)], 'sha256': sha(dest / PREF)}
    if without_finder(inventory(dest)) != want:
        raise SystemExit('Clone differs by more than the intended preference.')

    canary = TRIAL / 'IsolationCanary'
    if not canary.exists():
        canary.write_text('protected\n')
    denied = [OLD, RENDER, ROOT / 'source', canary] + [p for p in TRIAL.iterdir() if p.is_dir() and p != dest]
    sandbox = dest / 'sandbox.sb'
    sandbox.write_text((OLD / 'StringScanControl.sb').read_text()
                       + '\n(deny file-write*\n' + ''.join(f'  (subpath "{p}")\n' for p in denied) + ')\n')
    (dest / 'staged.json').write_text(json.dumps({'variant': variant, 'edits': edits, 'executable_sha256': EXPECTED}, indent=2))
    return dest


def engine_markers(dest):
    log = dest / DATA / 'Logs/Launch.log'
    text = log.read_text(errors='replace') if log.is_file() else ''
    out = {}
    first = re.search(r'\[(\d+\.\d+)\]', text)
    if first:
        out['first_log_s'] = float(first.group(1))
    for name, pattern in MARKERS.items():
        match = pattern.search(text)
        if match:
            out[name] = float(match.group(1))
    return out


def pipelines(dest):
    """Counts by pipeline class: mtl.* rows prove that the Metal renderer really ran."""
    con = sqlite3.connect((dest / WARMER).as_uri() + '?mode=ro', uri=True)
    try:
        return dict(con.execute('SELECT class, COUNT(*) FROM objects GROUP BY class'))
    finally:
        con.close()


def launch(dest, variant, hud, preflight):
    # Imported here because the module reads macOS-only receipts at import time.
    from run_trial import ORIGINAL, ORIGINAL_SAVE, PREFLIGHT, R
    originals = lambda: sha(ORIGINAL) == R['source_game_sha256'] and sha(ORIGINAL_SAVE) == SAVE_HASH
    if not originals():
        raise SystemExit('The installed game or original save is not the expected version.')
    env = {k: v for k, v in os.environ.items() if not k.startswith(('DYLD_', 'MTL_'))}
    env.update(HOME=str(dest / 'Home'), CFFIXED_USER_HOME=str(dest / 'Home'), TMPDIR=str(dest / 'Tmp') + '/')
    if hud:
        env['MTL_HUD_ENABLED'] = '1'
    box = ['/usr/bin/sandbox-exec', '-f', str(dest / 'sandbox.sb')]
    subprocess.run(box + ['/usr/bin/python3', '-B', '-c', PREFLIGHT, str(TRIAL / 'IsolationCanary')], env=env, check=True)
    if preflight:
        print('Preflight passed. The game was not started.')
        return
    check_quiescent()
    started = time.strftime('%Y-%m-%d %H:%M:%S')
    print('LAUNCH', started, flush=True)
    clock = time.monotonic()
    with (dest / 'game.log').open('xb') as log:
        proc = subprocess.Popen(box + [str(dest / EXE)], env=env, cwd=str(dest), stdout=log, stderr=subprocess.STDOUT)
        (dest / 'running.json').write_text(json.dumps({'pid': proc.pid}))
        status = proc.wait()
    prefs = (dest / PREF).read_bytes()
    result = {
        'run': dest.name, 'variant': variant, 'hud': hud, 'started': started, 'exit': status,
        'seconds': round(time.monotonic() - clock, 1), **engine_markers(dest), 'pipelines': pipelines(dest),
        'preferences_after': {name: values(prefs, path).get(name) for path, name, _, _ in VARIANTS[variant]},
        'originals_unchanged': originals(), 'save_unchanged': sha(dest / SAVE) == SAVE_HASH,
    }
    (dest / 'result.json').write_text(json.dumps(result, indent=2))
    print(json.dumps(result, indent=2))
    if not result['originals_unchanged']:
        raise SystemExit('STOP: the installed game or original save changed.')


def capture():
    from plan_capture import checked_path
    for dest in sorted(TRIAL.glob('*-[0-9][0-9]')):
        if not (dest / 'running.json').is_file() or (dest / 'result.json').is_file():
            continue
        pid = json.loads((dest / 'running.json').read_text())['pid']
        children = subprocess.run(['/usr/bin/pgrep', '-x', 'XCOM 2 WotC'], capture_output=True, text=True).stdout.split()
        for candidate in {str(pid), *children}:
            try:
                checked_path(int(candidate), dest / EXE, EXPECTED)
            except (ValueError, OSError):
                continue
            out = dest / f'trace-{time.strftime("%H%M%S")}.trace'
            print('Recording 30 seconds. Return to the game and keep the camera still.', flush=True)
            subprocess.run(['/usr/bin/xcrun', 'xctrace', 'record', '--template', 'Game Performance', '--attach', candidate,
                            '--time-limit', '30s', '--output', str(out)], check=True)
            print('Saved', out)
            return
    raise SystemExit('No running trial found. Start one first.')


def report():
    columns = ('run', 'exit', 'first_log_s', 'saves_checked_s', 'tactical_map_s', 'loading_movie_s')
    print(' | '.join(columns))
    for path in sorted(TRIAL.glob('*/result.json')):
        row = json.loads(path.read_text())
        print(' | '.join(str(row.get(c, '-')) for c in columns))


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('variant', nargs='?', choices=sorted(VARIANTS))
    p.add_argument('--preflight', action='store_true')
    p.add_argument('--hud', action='store_true', help="show Apple's Metal performance HUD")
    p.add_argument('--capture', action='store_true')
    p.add_argument('--report', action='store_true')
    a = p.parse_args()
    if a.report:
        return report()
    if a.capture:
        return capture()
    if not a.variant:
        p.error('choose a variant')
    check_quiescent()
    with (OLD / 'benchmark.lock').open('a') as lock:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        print(f'Preparing a fresh isolated copy for "{a.variant}". Please wait for LAUNCH.', flush=True)
        dest = stage(a.variant)
        launch(dest, a.variant, a.hud, a.preflight)


if __name__ == '__main__':
    main()
