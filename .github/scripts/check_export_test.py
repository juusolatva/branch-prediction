#!/usr/bin/env python3
"""Negative integrity checks using the retained standard-profile example."""
import copy
import importlib.util
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location('checker', Path(__file__).with_name('check_export.py'))
checker = importlib.util.module_from_spec(spec)
spec.loader.exec_module(checker)


class IntegrityTests(unittest.TestCase):
    def setUp(self):
        self.records = checker.load(ROOT / 'examples/i5-8350U-standard.jsonl')

    def test_inconsistent_checksum(self):
        trial = next(r for r in self.records if r['type'] == 'trial')
        trial['result'] = int(trial['result']) ^ 1
        with self.assertRaisesRegex(checker.Failure, 'inconsistent result'):
            checker.check_trials(self.records)


if __name__ == '__main__':
    unittest.main()
