"""Offline tests for resource checks and finalized history comparisons. No nodes required."""
from pathlib import Path
import runpy
import unittest
from unittest.mock import patch

import finality

watch = runpy.run_path(str(Path(__file__).resolve().parents[1] / 'bin/jam-watch'))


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


if __name__ == '__main__':
    unittest.main()
