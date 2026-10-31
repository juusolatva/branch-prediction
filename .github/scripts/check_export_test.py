#!/usr/bin/env python3
"""Negative integrity checks using the retained standard-profile example."""
import copy
import importlib.util
from pathlib import Path
import unittest
import tempfile
import sys
sys.dont_write_bytecode = True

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

    def reject_structure(self, records, message):
        with self.assertRaisesRegex(checker.Failure, message):
            checker.check_structure(records)

    def test_duplicate_identities(self):
        for kind in ('meta', 'kernel', 'test', 'variant', 'trial', 'pair'):
            with self.subTest(kind=kind):
                records = copy.deepcopy(self.records)
                records.append(copy.deepcopy(next(r for r in records if r['type'] == kind)))
                self.reject_structure(records, 'duplicate')

    def test_false_trial_count(self):
        self.records[0]['trials'] = 99
        self.reject_structure(self.records, 'trial indices')

    def test_missing_selected_test(self):
        self.reject_structure([r for r in self.records if r.get('test') != 6], 'selected tests')

    def test_missing_row_with_all_observations(self):
        records = [r for r in self.records if not (r.get('test') == 6 and r.get('variant') == 0)]
        self.reject_structure(records, 'variant set')

    def test_missing_pair_with_all_observations(self):
        records = [r for r in self.records if r.get('pair') != 0]
        self.reject_structure(records, 'comparisons')

    def test_missing_nonfinal_trial(self):
        records = [r for r in self.records if not
                   (r['type'] == 'trial' and r['test'] == 1 and r['trial'] == 2)]
        for seq, r in enumerate(r for r in records if r['type'] == 'trial'):
            r['seq'] = seq
        self.reject_structure(records, 'trial indices')

    def test_orphan_pair_member(self):
        trial = next(r for r in self.records if r['type'] == 'trial' and r['test'] == 1)
        trial['variant'] = 99
        self.reject_structure(self.records, 'variant|member')

    def test_skip_cannot_hide_a_measured_cell(self):
        row = next(r for r in self.records if r['type'] == 'variant' and r['test'] == 5)
        row['params']['skipped'] = 1
        row['params']['reason'] = 2
        self.reject_structure(self.records, 'skip')

    def reject_report(self, text, message):
        variants = {(v['test'], v['variant']): v for v in self.records if v['type'] == 'variant'}
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'report.md'
            path.write_text(text)
            with self.assertRaisesRegex(checker.Failure, message):
                checker.check_report(self.records, variants, path)

    def test_duplicate_matrix_after_corruption(self):
        text = (ROOT / 'examples/i5-8350U-standard.md').read_text()
        start = text.index('**Misses per data branch')
        end = text.index('\n\n', text.index('|', start))
        table = text[start:end]
        bad = table.replace('0.008', '9.999', 1)
        self.assertNotEqual(bad, table)
        self.reject_report(text[:start] + bad + '\n\n' + table + text[end:], 'duplicate matrix')

    def test_duplicate_sections_rows_and_summaries(self):
        text = (ROOT / 'examples/i5-8350U-standard.md').read_text()
        for line, message in [('### Test 1 — Threshold Sum', 'duplicate.*section'),
                              ('| Sorted |', 'duplicate.*row'),
                              ('**Slowdown:**', 'summary'),
                              ('**Effective user-cycle rate during measurements:**', 'summary'),
                              ('**Loop-exit curve:**', 'duplicate.*curve')]:
            with self.subTest(line=line):
                actual = next(s for s in text.splitlines() if s.startswith(line))
                self.reject_report(text.replace(actual, actual+'\n'+actual, 1), message)

    def test_unexpected_summary_row(self):
        text = (ROOT / 'examples/i5-8350U-standard.md').read_text()
        row = next(s for s in text.splitlines() if s.startswith('| Sorted |'))
        self.reject_report(text.replace(row, row+'\n'+row.replace('Sorted', 'Invented'), 1), 'row labels')

    def test_site_statistics_corruption(self):
        self.records[0]['site_stats_version'] = 1
        variants = {(v['test'], v['variant']): v for v in self.records if v['type'] == 'variant'}
        for (test, _), v in variants.items():
            v['site_stats'] = checker.reconstructed_stats(self.records[0]['seed'], v['params']) if test == 5 else None
        checker.check_site_stats(self.records, variants)
        stats = next(v['site_stats'] for (test, _), v in variants.items() if test == 5)
        stats[0]['period'] += 1
        with self.assertRaisesRegex(checker.Failure, 'reconstructed streams'):
            checker.check_site_stats(self.records, variants)


if __name__ == '__main__':
    unittest.main()
