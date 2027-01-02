#!/usr/bin/env python3
"""Clone the verified control profile, apply one preference variant, launch it isolated, record results.

Every run gets a fresh APFS clone under Trials/, so runs can be repeated and never share state.
The installed game, its saves and the older profiles are read-only to the launched process.

  pref_trial.py VARIANT              clone, verify and launch
  pref_trial.py VARIANT --preflight  clone and verify only
  pref_trial.py VARIANT --accel PARTS --name NAME
                                     also insert accel.dylib with those parts (see accel/accel.c)
  pref_trial.py --play               play in a lasting copy, with the last build that proved itself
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
PLAY = ROOT / 'Play'  # the one copy that is reused, so progress in it is kept
PLAY_ACCEL = ROOT / 'accel-play'  # a build that has finished missions without a crash
PLAY_PARTS = ('alloc', 'find', 'loc', 'read', 'metal')
ACCEL_PARTS = ('alloc', 'find', 'loc', 'read', 'text', 'wait', 'overlap', 'metal', 'menu', 'trace', 'shaders', 'passes', 'prefetch', 'watch')  # watch only records timings
# Garbage collection stops play for 110 to 200 ms each time. Every 15 seconds is the stock setting.
GC_STOCK, GC_LONGER = b'TimeBetweenPurgingPendingKillObjects=15\r\n', b'TimeBetweenPurgingPendingKillObjects=120\r\n'
READS = ROOT / 'reads.txt'  # what earlier runs read from disk, for the prefetch part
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
MACOS = ('/System/', '/usr/libexec/', '/usr/sbin/')  # parts of macOS, which nobody should be asked to quit
SETTLE = 60  # seconds to let them finish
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
    deadline = time.monotonic() + SETTLE
    while left := [(cpu, pid, describe(pid)) for pid, cpu, _ in busy_now()]:
        if all(text.startswith(MACOS) for _, _, text in left):
            if time.monotonic() > deadline:
                print('Parts of macOS are still busy. Starting anyway.')
                break
            print('Waiting for macOS to finish: ' + ', '.join(sorted({Path(text.split()[0]).name for _, _, text in left if text})), flush=True)
            time.sleep(10)
            continue
        print('Still busy:')
        for cpu, pid, text in left:
            print(f'  {cpu:.0f}% pid {pid}: {text}')
        answer = input('Quit these, then press Return to check again. Type RUN to test anyway, or STOP: ').strip().upper()
        if answer == 'STOP':
            raise SystemExit('Stopped. The game was not started.')
        if answer == 'RUN':
            break
    return busy_now()


def list_every_shader(database):
    """Make the game build every shader in its list at the menu, not only those already used on this kind of Mac.

    Each entry says which systems it is for. Apple's graphics chips match nothing in the list that came with the game.
    """
    con = sqlite3.connect(database)
    try:
        with con:
            return con.execute("UPDATE objects SET filter0=-1, filter1=-1, filter2=0, filter3=0, filter4=0 WHERE class LIKE 'd3d.%'").rowcount
    finally:
        con.close()


def shaders_built(log):
    """The count in each regular line of the add-on's log since the engine started."""
    return [int(n) for n in re.findall(r'metal pipelines=.*? shaders=(\d+)', log.partition('ENGINE READY')[2])]


def announce_shaders(proc, log):
    """Say when no shader has been built for about half a minute."""
    while proc.poll() is None:
        time.sleep(5)
        counts = shaders_built(log.read_text(errors='replace')) if log.is_file() else []
        if len(counts) > 12 and counts[-1] == counts[-6]:
            print(f'\nDone: {counts[-1]} shaders built. Quit the game now.', flush=True)
            subprocess.run(['/usr/bin/say', 'The shaders are ready. You can quit the game.'], check=False)
            return


def merge_reads(new, old):
    """One list of what to read ahead: this run's in the order it was needed, then anything only earlier runs needed."""
    return '\n'.join(dict.fromkeys(new.splitlines() + old.splitlines())) + '\n'


def keep_reads(dest):
    path = dest / 'Accel/reads.txt'
    if path.is_file() and path.stat().st_size:
        # Files inside this copy have another path in the next one, so only the shared game and mod files are listed.
        shared = ''.join(line for line in path.read_text().splitlines(True) if str(dest) not in line)
        READS.write_text(merge_reads(shared, READS.read_text() if READS.is_file() else ''))


def observe(proc, seen):
    """While the game runs, note what else is busy."""
    while proc.poll() is None:
        for _, cpu, name in busy_now():
            if name != Path(EXE).name:
                seen[name] = max(cpu, seen.get(name, 0))
        time.sleep(5)


HUD_LINE = re.compile(r'^(\d{4}-\d\d-\d\d \d\d:\d\d:\d\d\.\d+).*metal-HUD: ([\d.,]+)', re.M)


def frames(text):
    """(wall time, present interval ms, GPU ms) per frame, from the once-a-second lines of Apple's Metal HUD."""
    out = []
    for stamp, body in HUD_LINE.findall(text):
        when = time.mktime(time.strptime(stamp[:19], '%Y-%m-%d %H:%M:%S'))
        numbers = [float(x) for x in body.split(',') if x][3:]  # after frame number, graphics memory, process memory
        out += [(when, interval, gpu) for interval, gpu in zip(numbers[::2], numbers[1::2])]
    return out


def hud_text(dest, started):
    """The HUD logs to the console, which may be the game's own output or only the system log."""
    text = (dest / 'game.log').read_text(errors='replace')
    if HUD_LINE.search(text):
        return text
    return subprocess.run(['/usr/bin/log', 'show', '--start', started, '--info', '--predicate', 'eventMessage CONTAINS "metal-HUD:"'],
                          capture_output=True, text=True, errors='replace').stdout


def frame_summary(rows, phases):
    """Frame pacing for each (name, start, end) phase in wall time."""
    out = {}
    for name, start, end in phases:
        part = [x for x in rows if start <= x[0] < end and x[1] > 0]
        if part:
            intervals, gpu = sorted(x[1] for x in part), sorted(x[2] for x in part)
            at = lambda values, q: round(values[min(len(values) - 1, int(q * len(values)))], 1)
            out[name] = {'frames': len(part), 'fps': round(1000 * len(part) / sum(intervals), 1), 'p50_ms': at(intervals, .5),
                         'p95_ms': at(intervals, .95), 'p99_ms': at(intervals, .99), 'over_50_ms': sum(x > 50 for x in intervals),
                         'gpu_p50_ms': at(gpu, .5), 'gpu_p95_ms': at(gpu, .95)}
    return out


def phases(log, ready, end):
    """Menu, loading and mission windows in wall time. The engine log ties its own clock to the wall once, when it opens."""
    opened = re.search(r'\[(\d+\.\d+)\] Log: Log file open, (\S+ \S+)', log)
    movie = re.search(r'\[(\d+\.\d+)\].*LOADING MOVIE TIME: (\d+\.\d+) sec', log)
    if not (opened and movie and ready):
        return [('menu', ready, end)] if ready else []
    zero = time.mktime(time.strptime(opened.group(2), '%m/%d/%y %H:%M:%S')) - float(opened.group(1))
    loaded = zero + float(movie.group(1))
    begun = loaded - float(movie.group(2))
    return [('menu', ready, begun), ('loading', begun, loaded), ('mission', loaded, end)]


def write_frames(dest, started, wall, accel_log):
    rows = frames(hud_text(dest, started))
    (dest / 'frames.csv').write_text('wall_s,interval_ms,gpu_ms\n' + ''.join(f'{a - wall:.0f},{b},{c}\n' for a, b, c in rows))
    log = dest / DATA / 'Logs/Launch.log'
    ready = accel_log.get('engine_ready_s') and wall + accel_log.get('code_started_s', 0) + accel_log['engine_ready_s']
    return frame_summary(rows, phases(log.read_text(errors='replace') if log.is_file() else '', ready, time.time()))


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


def add_accelerator(dest, source):
    """Copy the add-on into the run and sign it there. The build receipt pins the exact bytes."""
    receipt = json.loads((source / 'receipt.json').read_text())
    folder = dest / 'Accel'
    folder.mkdir(mode=0o700, exist_ok=True)
    for name, want in receipt.items():
        if sha(source / name) != want:
            raise SystemExit(f'{name} does not match its build receipt.')
        (folder / name).unlink(missing_ok=True)  # macOS kills a signed file that was overwritten in place
        shutil.copyfile(source / name, folder / name)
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
    slow = []
    for line in lines:
        match = re.match(r'\[\s*(\d+\.\d+)\] ENGINE READY', line)
        if match:
            out['engine_ready_s'] = float(match.group(1))
        if '] SLOW FRAME ' in line:
            slow.append({name: float(ms) for name, ms in re.findall(r'(\w+)=(\d+)', line)})
    # Causes can overlap, because they run on different threads. They do not add up to the total.
    out['slow_frames'] = {'count': len(slow), **{f'{k}_ms': sum(x[k] for x in slow) for k in (slow[0] if slow else ())}}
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


def edit_ini(ini, scale=100):
    """Collect garbage less often. Below 100, also draw the 3D scene at that percentage of the width and height."""
    edits = [(GC_STOCK, GC_LONGER)]
    if scale != 100:
        edits += [(b'\r\nScreenPercentage=100.000000\r\n', b'\r\nScreenPercentage=%d.000000\r\n' % scale),
                  (b'\r\nUpscaleScreenPercentage=False\r\n', b'\r\nUpscaleScreenPercentage=True\r\n')]
    for old, new in edits:
        if ini.count(old) != 1:
            raise SystemExit(f'A setting is not where it was: {old.decode().strip()}')
        ini = ini.replace(old, new)
    return ini


def stage(variant, name, scale=100):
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
    changed = [PREF]
    if variant != 'control':
        (dest / INI).write_bytes(edit_ini((dest / INI).read_bytes(), scale))
        changed.append(INI)
    for path in changed:
        want[str(path)] = {**want[str(path)], 'sha256': sha(dest / path)}
    if without_finder(inventory(dest)) != want:
        raise SystemExit('Clone differs by more than the intended settings.')

    canary = TRIAL / 'IsolationCanary'
    if not canary.exists():
        canary.write_text('protected\n')
    denied = [OLD, RENDER, ROOT / 'source', PLAY, canary] + [p for p in TRIAL.iterdir() if p.is_dir() and p != dest]
    sandbox = dest / 'sandbox.sb'
    sandbox.write_text((OLD / 'StringScanControl.sb').read_text()
                       + '\n(deny file-write*\n' + ''.join(f'  (subpath "{p}")\n' for p in denied) + ')\n')
    (dest / 'staged.json').write_text(json.dumps({'variant': variant, 'edits': edits, 'scale': scale, 'executable_sha256': EXPECTED}, indent=2))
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


def prepare(dest, hud, accel, fps, source=ACCEL):
    """Environment and command for a sandboxed launch, after proving that the sandbox holds and the add-on's tests pass."""
    from run_trial import PREFLIGHT  # reads macOS-only receipts at import time
    env = {k: v for k, v in os.environ.items() if not k.startswith(('DYLD_', 'MTL_'))}
    env.update(HOME=str(dest / 'Home'), CFFIXED_USER_HOME=str(dest / 'Home'), TMPDIR=str(dest / 'Tmp') + '/')
    if hud:
        env.update(MTL_HUD_ENABLED='1', MTL_HUD_LOG_ENABLED='1')
    box = ['/usr/bin/sandbox-exec', '-f', str(dest / 'sandbox.sb')]
    subprocess.run(box + ['/usr/bin/python3', '-B', '-c', PREFLIGHT, str(TRIAL / 'IsolationCanary')], env=env, check=True)
    command = [str(dest / EXE)]
    if accel:
        folder = add_accelerator(dest, source)
        subprocess.run(box + [str(folder / 'accel-test')], env=env, check=True, timeout=300)
        # env is needed because macOS strips DYLD_ variables when it starts sandbox-exec itself.
        command = ['/usr/bin/env', f'DYLD_INSERT_LIBRARIES={folder / "accel.dylib"}', f'X2A={",".join(accel)}',
                   f'X2A_DIR={folder}', f'X2A_READS={READS}', f'X2A_FPS={fps}'] + command
    return env, box + command


def play():
    """Start the lasting copy. The first time, make it from the control profile. Saves are backed up before every start."""
    if not PLAY.exists():
        print('Making your copy. This happens once.', flush=True)
        stage('metal', 'play').rename(PLAY)
    if sha(PLAY / EXE) != EXPECTED:
        raise SystemExit('The game in the Play folder is not the expected build.')
    stamp = time.strftime('%Y%m%d-%H%M%S')
    backup = PLAY / 'SaveBackups' / stamp
    backup.parent.mkdir(mode=0o700, exist_ok=True)
    subprocess.run(['/bin/cp', '-cRP', str(PLAY / DATA / 'SaveData'), str(backup)], check=True)
    env, command = prepare(PLAY, False, PLAY_PARTS, 0, PLAY_ACCEL)
    check_quiescent()
    quiet_the_mac()
    print('LAUNCH', flush=True)
    began = time.time()
    with (PLAY / f'game-{stamp}.log').open('xb') as log:
        status = subprocess.run(command, env=env, cwd=str(PLAY), stdout=log, stderr=subprocess.STDOUT).returncode
    if status:
        save_crash_report(PLAY, began)
    print(f'The game closed with status {status}. Your saves from before this session are in {backup}')


def launch(dest, variant, hud, preflight, accel=(), fps=0, announce=False):
    # Imported here because the module reads macOS-only receipts at import time.
    from run_trial import ORIGINAL, ORIGINAL_SAVE, R
    originals = lambda: sha(ORIGINAL) == R['source_game_sha256'] and sha(ORIGINAL_SAVE) == SAVE_HASH
    if not originals():
        raise SystemExit('The installed game or original save is not the expected version.')
    env, command = prepare(dest, hud, accel, fps)
    if preflight:
        print('Preflight passed. The game was not started.')
        return
    check_quiescent()
    busy_before = quiet_the_mac()
    started = time.strftime('%Y-%m-%d %H:%M:%S')
    print('LAUNCH', started, flush=True)
    clock, wall = time.monotonic(), time.time()
    with (dest / 'game.log').open('xb') as log:
        proc = subprocess.Popen(command, env=env, cwd=str(dest), stdout=log, stderr=subprocess.STDOUT)
        (dest / 'running.json').write_text(json.dumps({'pid': proc.pid}))
        busy_during = {}
        threading.Thread(target=observe, args=(proc, busy_during), daemon=True).start()
        if announce:
            threading.Thread(target=announce_shaders, args=(proc, dest / 'Accel/accel.log'), daemon=True).start()
        status = proc.wait()
    prefs = (dest / PREF).read_bytes()
    accel_log = accelerator_log(dest, wall) if accel else {}
    result = {
        'run': dest.name, 'variant': variant, 'accel': list(accel), 'fps_limit': fps, 'hud': hud, 'started': started, 'exit': status,
        'busy_before': busy_before, 'busy_during': dict(busy_during),
        'seconds': round(time.monotonic() - clock, 1), **engine_markers(dest, wall), 'pipelines': pipelines(dest),
        'preferences_after': {name: values(prefs, path).get(name) for path, name, _, _ in VARIANTS[variant]},
        **accel_log, 'frames': write_frames(dest, started, wall, accel_log) if hud else {},
        'crash_report': status != 0 and save_crash_report(dest, wall),
        'originals_unchanged': originals(), 'save_unchanged': sha(dest / SAVE) == SAVE_HASH,
    }
    (dest / 'result.json').write_text(json.dumps(result, indent=2))
    keep_reads(dest)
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
    p.add_argument('--fps', type=int, default=0, help='hold Metal frames to this even pace; needs the metal part')
    p.add_argument('--scale', type=int, choices=range(50, 101), default=100, metavar='50-100', help='3D resolution in percent; not for the control')
    p.add_argument('--every-shader', action='store_true', help='build every listed shader at the menu; needs Metal and the metal part')
    p.add_argument('--name', help='run folder name, defaults to the variant')
    p.add_argument('--play', action='store_true')
    p.add_argument('--capture', action='store_true')
    p.add_argument('--report', action='store_true')
    a = p.parse_args()
    if a.report:
        return report()
    if a.capture:
        return capture()
    if not a.variant and not a.play:
        p.error('choose a variant')
    accel = [x for x in a.accel.split(',') if x]
    if not set(accel) <= set(ACCEL_PARTS):
        p.error('unknown accelerator part')
    name = a.name or a.variant or 'play'
    if a.every_shader and (a.variant != 'metal' or 'metal' not in accel):
        p.error('--every-shader needs the metal variant and the metal part')
    if not re.fullmatch(r'[a-z][a-z-]*', name):
        p.error('run names use lowercase letters and dashes')
    check_quiescent()
    with (OLD / 'benchmark.lock').open('a') as lock:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        if a.play:
            return play()
        print(f'Preparing a fresh isolated copy for "{name}". Please wait for LAUNCH.', flush=True)
        dest = stage(a.variant, name, a.scale)
        if a.every_shader:
            print(f'{list_every_shader(dest / WARMER)} shaders listed.', flush=True)
        launch(dest, a.variant, a.hud, a.preflight, accel, a.fps, a.every_shader)


if __name__ == '__main__':
    main()
