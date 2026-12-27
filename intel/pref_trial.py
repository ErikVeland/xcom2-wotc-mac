#!/usr/bin/env python3
"""Clone the verified control profile, apply one preference variant, launch it isolated, record results.

Every run gets a fresh APFS clone under Trials/, so runs can be repeated and never share state.
The installed game, its saves and the older profiles are read-only to the launched process.

  pref_trial.py VARIANT              clone, verify and launch
  pref_trial.py VARIANT --preflight  clone and verify only
  pref_trial.py VARIANT --accel PARTS --name NAME
                                     also insert accel.dylib with those parts (see accel/accel.c)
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
import threading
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
ACCEL = ROOT / 'accel'
ACCEL_PARTS = ('alloc', 'find', 'loc', 'read', 'metal', 'watch')  # watch only records timings
PARTS = ('Home', 'XCOM 2 WotC.app', 'XCOM2Data')
MARKERS = {
    'saves_checked_s': re.compile(r'\[(\d+\.\d+)\].*OnlineEventMgr waited'),
    'tactical_map_s': re.compile(r'XCom_Maps: , \S+, , (\d+\.\d+)'),
    'loading_movie_s': re.compile(r'LOADING MOVIE TIME: (\d+\.\d+) sec'),
}
# macOS background work that is safe to end: it restarts by itself and holds nothing unsaved.
BACKGROUND = {'photolibraryd', 'photoanalysisd', 'cloudphotod', 'mediaanalysisd', 'mediaanalysisd-access', 'mdworker_shared',
              'suggestd', 'knowledgeconstructiond', 'triald'}
IGNORED = {'WindowServer', 'ps'}
BUSY = 40  # percent of one core


def busy(listing):
    """(pid, percent, name) for each busy process, from `ps -Ao pid=,pcpu=,comm=`, busiest first."""
    rows = [line.split(None, 2) for line in listing.splitlines()]
    found = [(int(pid), float(cpu), Path(path.strip()).name) for pid, cpu, path in rows]
    return sorted((x for x in found if x[1] >= BUSY and x[2] not in IGNORED and x[0] != os.getpid()), key=lambda x: -x[1])


def busy_now():
    return busy(subprocess.run(['/bin/ps', '-Ao', 'pid=,pcpu=,comm='], capture_output=True, text=True, check=True).stdout)


def describe(pid):
    """A process's full command and what started it, since a name like `git` alone does not say whose it is."""
    field = lambda name, of: subprocess.run(['/bin/ps', '-o', f'{name}=', '-p', of], capture_output=True, text=True).stdout.strip()
    return f"{field('command', str(pid))[:200]}\n      started by {field('command', field('ppid', str(pid)) or '1')[:120]}"


def quiet_the_mac():
    """End known background hogs. Name anything else, which may hold unsaved work, and let the person decide."""
    for _ in range(3):
        hogs = [x for x in busy_now() if x[2] in BACKGROUND]
        if not hogs:
            break
        for pid, cpu, name in hogs:
            print(f'Ending {name} ({cpu:.0f}% CPU)', flush=True)
            subprocess.run(['/bin/kill', str(pid)], check=False)
        time.sleep(5)
    while left := busy_now():
        print('Still busy:')
        for pid, cpu, _ in left:
            print(f'  {cpu:.0f}% pid {pid}: {describe(pid)}')
        answer = input('Quit these, then press Return to check again. Type RUN to test anyway, or STOP: ').strip().upper()
        if answer == 'STOP':
            raise SystemExit('Stopped. The game was not started.')
        if answer == 'RUN':
            break
    return left


def observe(dest, proc, seen):
    """While the game runs, note what else is busy, and take two short stack samples: one loading, one in the menu."""
    ready = None
    due = {'loading': 40, 'menu': None}
    clock = time.monotonic()
    while proc.poll() is None:
        elapsed = time.monotonic() - clock
        for _, cpu, name in busy_now():
            if name != Path(EXE).name:
                seen[name] = max(cpu, seen.get(name, 0))
        log = dest / 'Accel/accel.log'
        if ready is None and log.is_file() and 'ENGINE READY' in log.read_text(errors='replace'):
            ready, due['menu'] = elapsed, elapsed + 60
        for name, at in due.items():
            if at is not None and elapsed >= at:
                due[name] = None
                subprocess.run(['/usr/bin/sample', str(proc.pid), '2', '-file', str(dest / f'{name}.sample.txt')],
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=False)
        time.sleep(10)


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


def add_accelerator(dest):
    """Copy the add-on into the run and sign it there. The build receipt pins the exact bytes."""
    receipt = json.loads((ACCEL / 'receipt.json').read_text())
    folder = dest / 'Accel'
    folder.mkdir(mode=0o700)
    for name, want in receipt.items():
        if sha(ACCEL / name) != want:
            raise SystemExit(f'{name} does not match its build receipt.')
        shutil.copyfile(ACCEL / name, folder / name)
        (folder / name).chmod(0o700)
        subprocess.run(['/usr/bin/codesign', '--force', '--sign', '-', str(folder / name)], check=True)
    return folder


def accelerator_log(dest, launched):
    """The log's own clock starts when the add-on loads, so also report how long after launch that was."""
    path = dest / 'Accel/accel.log'
    lines = path.read_text(errors='replace').splitlines() if path.is_file() else []
    out = {'accel_last': next((x for x in reversed(lines) if '] alloc malloc=' in x), None),
           'accel_skipped_parts': [x for x in lines if '] SKIP' in x]}
    born = getattr(path.stat(), 'st_birthtime', None) if lines else None
    if born:
        out['code_started_s'] = round(born - launched, 1)
    for line in lines:
        match = re.match(r'\[\s*(\d+\.\d+)\] ENGINE READY', line)
        if match:
            out['engine_ready_s'] = float(match.group(1))
    return out


def save_crash_report(dest, since):
    """macOS writes the report a few seconds after a crash. Keep a copy with the run."""
    folder = Path('/Users/veland/Library/Logs/DiagnosticReports')
    for _ in range(15):
        found = [p for p in folder.glob('XCOM 2 WotC*.ips') if p.stat().st_mtime >= since]
        if found:
            newest = max(found, key=lambda p: p.stat().st_mtime)
            shutil.copyfile(newest, dest / 'crash.ips')
            return True
        time.sleep(2)
    return False


def stage(variant, name):
    disk_floor()
    for path, want in ((EXE, EXPECTED), (INI, INI_HASH), (PREF, PREF_SHA), (MODS, MODHASH), (SAVE, SAVE_HASH)):
        if sha(SRC / path) != want:
            raise SystemExit(f'Control profile changed: {path.name}')
    verified = json.loads((RENDER / 'Trials/rollback-receipt.json').read_text())['manifest']
    if without_finder(inventory(SRC)) != without_finder(verified):
        raise SystemExit('Control profile differs from the snapshot of the last good run.')
    dest = next_run(name)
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


def engine_markers(dest, launched):
    """Ignores the older log that every copy starts with, in case this run ended before writing its own."""
    log = dest / DATA / 'Logs/Launch.log'
    text = log.read_text(errors='replace') if log.is_file() and log.stat().st_mtime >= launched else ''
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


def launch(dest, variant, hud, preflight, accel=()):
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
    command = [str(dest / EXE)]
    if accel:
        folder = add_accelerator(dest)
        subprocess.run(box + [str(folder / 'accel-test')], env=env, check=True, timeout=300)
        # env is needed because macOS strips DYLD_ variables when it starts sandbox-exec itself.
        command = ['/usr/bin/env', f'DYLD_INSERT_LIBRARIES={folder / "accel.dylib"}', f'X2A={",".join(accel)}',
                   f'X2A_DIR={folder}'] + command
    if preflight:
        print('Preflight passed. The game was not started.')
        return
    check_quiescent()
    busy_before = quiet_the_mac()
    started = time.strftime('%Y-%m-%d %H:%M:%S')
    print('LAUNCH', started, flush=True)
    clock, wall = time.monotonic(), time.time()
    with (dest / 'game.log').open('xb') as log:
        proc = subprocess.Popen(box + command, env=env, cwd=str(dest), stdout=log, stderr=subprocess.STDOUT)
        (dest / 'running.json').write_text(json.dumps({'pid': proc.pid}))
        busy_during = {}
        threading.Thread(target=observe, args=(dest, proc, busy_during), daemon=True).start()
        status = proc.wait()
    prefs = (dest / PREF).read_bytes()
    result = {
        'run': dest.name, 'variant': variant, 'accel': list(accel), 'hud': hud, 'started': started, 'exit': status,
        'busy_before': busy_before, 'busy_during': dict(busy_during),
        'seconds': round(time.monotonic() - clock, 1), **engine_markers(dest, wall), 'pipelines': pipelines(dest),
        'preferences_after': {name: values(prefs, path).get(name) for path, name, _, _ in VARIANTS[variant]},
        **(accelerator_log(dest, wall) if accel else {}),
        'crash_report': status != 0 and save_crash_report(dest, wall),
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
    columns = ('run', 'exit', 'first_log_s', 'saves_checked_s', 'engine_ready_s', 'tactical_map_s', 'loading_movie_s')
    print(' | '.join(columns))
    for path in sorted(TRIAL.glob('*/result.json')):
        row = json.loads(path.read_text())
        print(' | '.join(str(row.get(c, '-')) for c in columns))


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('variant', nargs='?', choices=sorted(VARIANTS))
    p.add_argument('--preflight', action='store_true')
    p.add_argument('--hud', action='store_true', help="show Apple's Metal performance HUD")
    p.add_argument('--accel', default='', help='comma-separated: ' + ', '.join(ACCEL_PARTS))
    p.add_argument('--name', help='run folder name, defaults to the variant')
    p.add_argument('--capture', action='store_true')
    p.add_argument('--report', action='store_true')
    a = p.parse_args()
    if a.report:
        return report()
    if a.capture:
        return capture()
    if not a.variant:
        p.error('choose a variant')
    accel = [x for x in a.accel.split(',') if x]
    if not set(accel) <= set(ACCEL_PARTS):
        p.error('unknown accelerator part')
    name = a.name or a.variant
    if not re.fullmatch(r'[a-z][a-z-]*', name):
        p.error('run names use lowercase letters and dashes')
    check_quiescent()
    with (OLD / 'benchmark.lock').open('a') as lock:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        print(f'Preparing a fresh isolated copy for "{name}". Please wait for LAUNCH.', flush=True)
        dest = stage(a.variant, name)
        launch(dest, a.variant, a.hud, a.preflight, accel)


if __name__ == '__main__':
    main()
