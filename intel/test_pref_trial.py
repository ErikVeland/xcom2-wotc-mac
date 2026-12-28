"""Offline tests for the preference trials. No game files needed: python3 -B -m unittest test_pref_trial"""
import json
import shutil
import sqlite3
import tempfile
import time
import unittest
from hashlib import sha256
from pathlib import Path
from unittest import mock

import pref_trial
from pref_transform import D3D, SETUP, VARIANTS, transform, values

TEMPLATE = '''<?xml version="1.0" encoding="UTF-8"?>
<registry>
    <key name="HKEY_CURRENT_USER">
        <key name="Software">
            <key name="Feral Interactive">
                <key name="XCOM 2 WotC">
                    <key name="Setup">
                        <value name="XCOM2MinCreateTimeFilter" type="integer">0</value>
                        <value name="XCOM2OnlyWarmSlowShadersOnLoadingScreen" type="integer">0</value>
                    </key>
                </key>
            </key>
            <key name="IndirectX">
                <key name="Direct3D">
                    <key name="Config">
                        <value name="EnableScaryPinnedMap" type="integer">0</value>
                        <value name="UseMTGL" type="integer">1</value>
                    </key>
                </key>
            </key>
        </key>
    </key>
</registry>
'''


class Accelerator(unittest.TestCase):
    def test_log_summary(self):
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / 'Accel').mkdir()
            (Path(tmp) / 'Accel/accel.log').write_text(
                '[    0.00] alloc on\n[    0.00] SKIP metal\n[   41.25] ENGINE READY (x)\n[   41.25] alloc malloc=5\n[   46.00] alloc malloc=9\n'
                '[   50.00] SLOW FRAME total=100 gc=90\n[   51.00] SLOW FRAME total=200 gc=0\n')
            out = pref_trial.accelerator_log(Path(tmp), 0)
        self.assertEqual(out['engine_ready_s'], 41.25)
        self.assertTrue(out['accel_last'].endswith('malloc=9'))
        self.assertEqual(len(out['accel_skipped_parts']), 1)
        self.assertEqual(out['slow_frames'], {'count': 2, 'total_ms': 300, 'gc_ms': 90})


class Play(unittest.TestCase):
    def test_keeps_progress_and_backs_up_saves(self):
        with tempfile.TemporaryDirectory() as tmp:
            root, made = Path(tmp), []

            def stage(variant, name):
                made.append(variant)
                saves = root / 'play-01' / pref_trial.DATA / 'SaveData'
                saves.mkdir(parents=True)
                (saves / 'save_1').write_text('old')
                return root / 'play-01'

            def run(command, **_):
                if command[0] == '/bin/cp':
                    shutil.copytree(command[2], command[3])
                return mock.Mock(returncode=0)

            play = root / 'Play'
            with mock.patch.multiple(pref_trial, PLAY=play, stage=stage, sha=lambda _: pref_trial.EXPECTED, check_quiescent=lambda: None,
                                     quiet_the_mac=lambda: [], prepare=lambda *_: ({}, ['game'])), \
                    mock.patch.object(pref_trial.subprocess, 'run', run), \
                    mock.patch.object(pref_trial.time, 'strftime', side_effect=['1', '2']), mock.patch('builtins.print'):
                pref_trial.play()
                (play / pref_trial.DATA / 'SaveData/save_1').write_text('new')
                pref_trial.play()
            self.assertEqual(made, ['metal'])
            self.assertEqual([(play / 'SaveBackups' / n / 'save_1').read_text() for n in '12'], ['old', 'new'])


class Transform(unittest.TestCase):
    def run_variant(self, name, text=TEMPLATE):
        data = text.encode()
        return data, *transform(data, name, sha256(data).hexdigest())

    def test_each_variant_changes_only_its_values(self):
        for name, edits in VARIANTS.items():
            for text in (TEMPLATE, TEMPLATE.replace('\n', '\r\n')):
                before, after, receipt = self.run_variant(name, text)
                self.assertEqual(len(receipt), len(edits))
                old, new = before.splitlines(True), after.splitlines(True)
                added = sum(e[2] is None for e in edits)
                self.assertEqual(len(new), len(old) + added)
                self.assertEqual(len(set(new) - set(old)), len(edits))
                for path, key, _, value in edits:
                    self.assertEqual(values(after, path)[key], value)

    def test_metal_value_lands_in_the_direct3d_key(self):
        _, after, _ = self.run_variant('metal')
        self.assertEqual(values(after, D3D)['UseMetal'], ('integer', '1'))
        self.assertNotIn('UseMetal', values(after, SETUP))

    def test_rejects_unverified_or_already_changed_preferences(self):
        with self.assertRaises(ValueError):
            transform(TEMPLATE.encode(), 'metal')
        with self.assertRaises(ValueError):
            self.run_variant('pinned-map', TEMPLATE.replace('PinnedMap" type="integer">0', 'PinnedMap" type="integer">1'))


class Results(unittest.TestCase):
    def test_markers_and_pipeline_classes(self):
        with tempfile.TemporaryDirectory() as tmp:
            dest = Path(tmp)
            log = dest / pref_trial.DATA / 'Logs/Launch.log'
            log.parent.mkdir(parents=True)
            log.write_text('[0020.05] Log: start\n[0065.31] Log: ###### OnlineEventMgr waited 0.00 seconds\n'
                           '[0100.00] XCom_Maps: , Plot_A, , 10.34\n[0110.00] Log: --- LOADING MOVIE TIME: 38.0 sec ---\n')
            self.assertEqual(pref_trial.engine_markers(dest, 0), {
                'first_log_s': 20.05, 'saves_checked_s': 65.31, 'tactical_map_s': 10.34, 'loading_movie_s': 38.0})
            self.assertEqual(pref_trial.engine_markers(dest, log.stat().st_mtime + 1), {})
            db = dest / pref_trial.WARMER
            db.parent.mkdir(parents=True, exist_ok=True)
            con = sqlite3.connect(db)
            con.execute('CREATE TABLE objects (id, class)')
            con.executemany('INSERT INTO objects VALUES (?, ?)', [(1, 'gl.rp'), (2, 'mtl.rp'), (3, 'mtl.rp')])
            con.commit()
            con.close()
            self.assertEqual(pref_trial.pipelines(dest), {'gl.rp': 1, 'mtl.rp': 2})

    def test_ini_edits_change_only_their_lines(self):
        ini = b'A=1\r\nTimeBetweenPurgingPendingKillObjects=15\r\nUpscaleScreenPercentage=False\r\nScreenPercentage=100.000000\r\nB=2\r\n'
        slower = ini.replace(b'Objects=15', b'Objects=120')
        self.assertEqual(pref_trial.edit_ini(ini), slower)
        self.assertEqual(pref_trial.edit_ini(ini, 75), slower.replace(b'=False', b'=True').replace(b'=100.', b'=75.'))
        with self.assertRaises(SystemExit):
            pref_trial.edit_ini(b'A=1\r\n')

    def test_every_shader_is_listed_and_pipelines_are_left_alone(self):
        with tempfile.TemporaryDirectory() as tmp:
            db = Path(tmp) / 'db'
            con = sqlite3.connect(db)
            con.execute('CREATE TABLE objects (class TEXT, filter0, filter1, filter2, filter3, filter4)')
            con.executemany('INSERT INTO objects VALUES (?,86,5,-1,0,0)', [('d3d.ps',), ('d3d.vs',), ('gl.rp',)])
            con.commit()
            self.assertEqual(pref_trial.list_every_shader(db), 2)
            rows = con.execute('SELECT class, filter0, filter1, filter2 FROM objects ORDER BY class').fetchall()
            con.close()
        self.assertEqual(rows, [('d3d.ps', -1, -1, 0), ('d3d.vs', -1, -1, 0), ('gl.rp', 86, 5, -1)])

    def test_shader_counts_start_with_the_engine(self):
        line = '| metal pipelines={0} s=0.1 failed=0 shaders={0} s=0.1 failed=0 skipped=0\n'
        log = line.format(3) + 'ENGINE READY (menu)\n' + line.format(7) + 'SLOW FRAME total=70 pipelines=1 shaders=2 gc=0\n' + line.format(9)
        self.assertEqual(pref_trial.shaders_built(log), [7, 9])

    def test_reads_keep_this_run_first(self):
        self.assertEqual(pref_trial.merge_reads('0 2 /b\n4 1 /a\n', '9 1 /c d\n0 2 /b\n1 1 /a\n'), '0 2 /b\n4 1 /a\n9 1 /c d\n1 1 /a\n')

    def test_busy_processes_are_named_and_sorted(self):
        listing = ('10000001  99.5 /System/Library/PrivateFrameworks/PhotoLibraryServices.framework/photolibraryd\n'
                   '10000002   3.0 /usr/sbin/cfprefsd\n10000003 140.0 /Applications/My App.app/Contents/MacOS/My App\n'
                   '10000004  60.0 /System/Library/WindowServer\n')
        self.assertEqual(pref_trial.busy(listing), [(10000003, 140.0, 'My App'), (10000001, 99.5, 'photolibraryd')])
        self.assertIn('photolibraryd', pref_trial.BACKGROUND)

    def test_frame_times_are_split_by_phase(self):
        text = ('2026-12-27 10:00:20.500 XCOM 2 WotC[1:2] metal-HUD: 1,900.0,5000.0,12.0,5.0,14.0,6.0\n'
                'unrelated\n2026-12-27 10:01:00.100 XCOM 2 WotC[1:2] metal-HUD: 3,900.0,5000.0,60.0,9.0\n'
                '2026-12-27 10:02:00.100 XCOM 2 WotC[1:2] metal-HUD: 4,900.0,5000.0,33.0,30.0\n')
        log = '[0010.00] Log: Log file open, 12/27/26 10:00:10\n[0080.00] Log: --- LOADING MOVIE TIME: 30.0 sec ---\n'
        zero = time.mktime((2026, 12, 27, 10, 0, 0, 0, 0, -1))
        rows = pref_trial.frames(text)
        self.assertEqual(rows[1], (zero + 20, 14.0, 6.0))
        spans = pref_trial.phases(log, zero + 15, zero + 200)
        self.assertEqual(spans, [('menu', zero + 15, zero + 50), ('loading', zero + 50, zero + 80), ('mission', zero + 80, zero + 200)])
        summary = pref_trial.frame_summary(rows, spans)
        self.assertEqual((summary['menu']['frames'], summary['menu']['fps']), (2, 76.9))
        self.assertEqual((summary['loading']['over_50_ms'], summary['mission']['gpu_p50_ms']), (1, 30.0))

    def test_missing_log_gives_no_markers(self):
        with tempfile.TemporaryDirectory() as tmp:
            self.assertEqual(pref_trial.engine_markers(Path(tmp), 0), {})

    def test_finder_files_are_ignored_but_mod_aliases_are_not(self):
        self.assertEqual(pref_trial.without_finder({
            'a/.DS_Store': {'sha256': 'x', 'mode': 1}, 'b/.DS_Store': {'link': '/mod'}, 'c': {'directory': True}}),
            {'b/.DS_Store': {'link': '/mod'}, 'c': {'directory': True}})


if __name__ == '__main__':
    unittest.main()
