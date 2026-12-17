"""Offline tests for resource checks, finalized history and watch sessions. No nodes required."""
import os
from pathlib import Path
import runpy
import shutil
import subprocess
import tempfile
import unittest
from unittest.mock import patch

import finality

ROOT = Path(__file__).resolve().parents[1]
watch = runpy.run_path(str(ROOT / 'bin/jam-watch'))


class Monitor(unittest.TestCase):
    def test_thresholds(self):
        normal = dict(level=1, swap_growth=0, rss=995, ram=4096, size=165, disk=2048,
                      free=5000, elapsed=45, seconds=900, exited=False, stalled=4,
                      has_slot=True, validators=6)
        reason = watch['stop_reason']
        self.assertIsNone(reason(**normal))
        for change, expected in [
            (dict(level=2), 'system memory pressure'),
            (dict(swap_growth=513), 'system memory pressure'),
            (dict(rss=4096), 'RAM limit'), (dict(size=2048), 'disk limit'),
            (dict(free=2047), 'disk limit'), (dict(elapsed=900), 'duration'),
            (dict(validators=5), 'missing validator'), (dict(exited=True), 'process exited'),
            (dict(stalled=61), 'finality stalled'),
            (dict(stalled=61, has_slot=False), None),
            (dict(stalled=111, has_slot=False), 'finality stalled'),
        ]:
            with self.subTest(change=change):
                self.assertEqual(reason(**{**normal, **change}), expected)

    def test_owned_groups(self):
        children = {}
        # Separate validator process group, its helper and an unrelated node.
        rows = "10 10 1 32 jamboree\n11 11 10 256 /bin/beam.smp\n11 12 11 8 helper\n40 40 1 999 beam.smp"
        with patch('subprocess.check_output', return_value=rows):
            self.assertEqual(watch['usage']([10], children), ({10: 296}, {11: 256}))
        with patch('subprocess.check_output', return_value="11 11 1 256 beam.smp"):
            self.assertEqual(watch['usage']([10], children)[0], {10: 256})
        with patch('subprocess.check_output', return_value="40 40 1 999 beam.smp"):
            self.assertEqual(watch['usage']([10], children), ({10: 0}, {}))
        self.assertFalse(children)

    def test_uneven_tips_and_fork(self):
        block = dict(slot=50, header_hash="A")
        tips = [block] * 5 + [dict(slot=51, header_hash="B")]
        self.assertIsNone(finality.common(tips, 51))
        with patch.object(finality, 'header', return_value=block):
            self.assertEqual(finality.common(tips, 50), [block] * 6)
        with patch.object(finality, 'header', return_value=dict(slot=50, header_hash="C")):
            with self.assertRaisesRegex(ValueError, 'Conflicting'):
                finality.common(tips, 50)
        with patch.object(finality, 'header', return_value=tips[-1]):
            with self.assertRaisesRegex(ValueError, 'Non-decreasing'):
                finality.common(tips, 50)


class ViewingSession(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        (self.root / 'tests').mkdir()
        (self.root / 'bin').mkdir()
        shutil.copy(ROOT / 'tests/network.sh', self.root / 'tests')
        (self.root / 'tests/finality.py').write_text('print("verified")\n')
        self.command('make', 'echo "Service id: 1"; echo "VM ID: 0"')
        self.command('jam-net', """
            case "$1" in
                up) mkdir -p build/net-runs/current ;;
                stats) for n in 1 2 3; do echo "service 1 package $n 65 pages 300 output segments OutOfGas"; done ;;
                down) echo shutdown; echo 'requested, done' > build/net-runs/current/stopped ;;
            esac
        """)
        # With three packages already available, only the viewing loop should sleep.
        self.command('sleep', """
            echo viewing
            case "$EVENT" in
                interrupt) kill -INT "$PPID" ;;
                limit) echo 'RAM limit, stopped' > build/net-runs/current/stopped ;;
                *) exit 99 ;;
            esac
        """)

    def command(self, name, body):
        path = self.root / 'bin' / name
        path.write_text('#!/bin/sh\n' + body + '\n')
        path.chmod(0o755)

    def session(self, *args, event=''):
        env = dict(os.environ, PATH=f"{self.root}/bin:{os.environ['PATH']}", EVENT=event)
        return subprocess.run(['tests/network.sh', *args], cwd=self.root, env=env, text=True,
                              capture_output=True, timeout=5)

    def test_batch_stops_automatically(self):
        result = self.session('gameboy')
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertNotIn('viewing', result.stdout)
        self.assertEqual(result.stdout.count('shutdown'), 1)

    def test_interrupt_after_verification(self):
        result = self.session('--watch', 'gameboy', event='interrupt')
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertLess(result.stdout.index('verified'), result.stdout.index('viewing'))
        self.assertEqual(result.stdout.count('shutdown'), 1)

    def test_supervisor_limit_ends_watch(self):
        result = self.session('--watch', 'gameboy', event='limit')
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('RAM limit', result.stdout)
        self.assertNotIn('shutdown', result.stdout)

    def test_watch_needs_one_port(self):
        for ports in [(), ('gameboy', 'doom')]:
            self.assertEqual(self.session('--watch', *ports).returncode, 2)
        self.assertFalse((self.root / 'build').exists())


if __name__ == '__main__':
    unittest.main()
