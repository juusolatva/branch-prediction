#!/usr/bin/env python3
"""Negative integrity checks using the retained example exports."""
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



class ThroughputTests(unittest.TestCase):
    """Test 7 rejections, on the revision-5 Test 7 example."""

    def setUp(self):
        self.records = checker.load(ROOT / 'examples/i5-8350U-test7-standard.jsonl')
        self.variants = {(v['test'], v['variant']): v for v in self.records if v['type'] == 'variant'}

    def row(self, label):
        return next(v for v in self.variants.values() if v['label'] == label)

    def test_example_passes(self):
        checker.check_structure(self.records)
        checker.check_t7_params(self.records, self.variants)
        checker.check_report(self.records, self.variants, ROOT / 'examples/i5-8350U-test7-standard.md')

    def test_changed_code_is_caught(self):
        self.row('N= 64 S= 8 P= 0 taken')['params']['code_hash'] ^= 1
        with self.assertRaisesRegex(checker.Failure, 're-emitted layout'):
            checker.check_t7_params(self.records, self.variants)

    def test_boundary_and_branch_counts(self):
        for name in ('cross32_sites', 'generated_branches', 'executed_padding'):
            with self.subTest(name=name):
                records = copy.deepcopy(self.records)
                variants = {(v['test'], v['variant']): v for v in records if v['type'] == 'variant'}
                row = next(v for v in variants.values() if v['label'] == 'N= 64 S=32 P=28 not-taken')
                row['params'][name] += 1
                with self.assertRaisesRegex(checker.Failure, f'{name} .* construction gives'):
                    checker.check_t7_params(records, variants)

    def test_wrong_result_is_caught(self):
        v = self.row('N= 64 S= 8 P= 0 jump')['variant']
        trial = next(t for t in self.records if t['type'] == 'trial' and t['test'] == 7 and t['variant'] == v)
        trial['result'] += 1
        with self.assertRaisesRegex(checker.Failure, 'results'):
            checker.check_t7_params(self.records, self.variants)

    def test_cell_outside_grid(self):
        self.row('N= 64 S= 8 P= 0 fill')['params']['spacing'] = 12
        with self.assertRaisesRegex(checker.Failure, 'grid cell'):
            checker.check_structure(self.records)

    def test_half_skipped_pair(self):
        prm = self.row('N=1024 S=64 P=28 fill')['params']
        prm['skipped'], prm['reason'] = 1, 2
        with self.assertRaisesRegex(checker.Failure, 'numbered|partly skipped'):
            checker.check_structure(self.records)

    def skip_pair(self, kinds):
        """The export as if the last geometry's pair of `kinds` had failed to
        map: its rows skipped (reason 2) and numbered after the measured
        rows, their trials and pair record gone, sequences renumbered."""
        records = copy.deepcopy(self.records)
        rows = [r for r in records if r['type'] == 'variant' and r['test'] == 7]
        last = max(rows, key=lambda r: r['variant'])['params']
        cell = (last['N'], last['placement'], last['spacing'])
        gone = {r['variant'] for r in rows if r['params']['kind'] in kinds and
                (r['params']['N'], r['params']['placement'], r['params']['spacing']) == cell}
        stay = sorted(r['variant'] for r in rows if r['variant'] not in gone)
        renumber = {old: new for new, old in enumerate(stay + sorted(gone))}
        out = []
        for r in records:
            if r['type'] in ('trial', 'pair') and r['test'] == 7 and (
                    r.get('variant') in gone or r.get('a') in gone):
                continue
            if r.get('test') == 7:
                for key in ('variant', 'a', 'b'):
                    if key in r:
                        r[key] = renumber[r[key]]
            if r['type'] == 'variant' and r['test'] == 7 and r['variant'] >= len(stay):
                r.update(kernel=None, work=0)
                r['params'].update(skipped=1, reason=2, entry=0)
            out.append(r)
        trials = [r for r in out if r['type'] == 'trial']
        for seq, t in enumerate(trials):
            t['seq'] = seq
        pairs = [r for r in out if r['type'] == 'pair']
        for n, pr in enumerate(pairs):
            for t in trials:
                if t['pair'] == pr['pair']:
                    t['pair'] = n
            pr['pair'] = n
        return out

    def test_one_skipped_pair_per_geometry(self):
        for kinds in ((0, 1), (2, 3)):
            with self.subTest(kinds=kinds):
                records = self.skip_pair(kinds)
                checker.check_structure(records)
                checker.check_pairs(records)
                variants = {(v['test'], v['variant']): v for v in records if v['type'] == 'variant'}
                checker.check_t7_params(records, variants)

    def test_backend_skip_needs_a_none_backend(self):
        kernel = next(k for k in self.records if k['type'] == 'kernel' and k['id'] == 'layout_chain')
        kernel['backend'] = 'none'
        with self.assertRaisesRegex(checker.Failure, 'backend skip state'):
            checker.check_structure(self.records)

    def test_test7_needs_revision_5(self):
        self.records[0]['revision'] = 4
        with self.assertRaisesRegex(checker.Failure, 'revision 5'):
            checker.check_structure(self.records)



class WorkingSetTests(unittest.TestCase):
    """Test 8 rejections, on the revision-6 Test 8 example."""

    def setUp(self):
        self.records = checker.load(ROOT / 'examples/i5-8350U-test8-standard.jsonl')
        self.variants = {(v['test'], v['variant']): v for v in self.records if v['type'] == 'variant'}

    def row(self, label):
        return next(v for v in self.variants.values() if v['label'] == label)

    def test_example_passes(self):
        checker.check_structure(self.records)
        checker.check_pair_inputs(self.records, self.variants)
        checker.check_t8_params(self.records, self.variants)
        checker.check_report(self.records, self.variants, ROOT / 'examples/i5-8350U-test8-standard.md')

    def test_other_seed_is_caught(self):
        self.records[0]['seed'] ^= 1
        with self.assertRaisesRegex(checker.Failure, 'input differs from the re-emitted layout'):
            checker.check_t8_params(self.records, self.variants)

    def test_route_statistics_are_rebuilt(self):
        for name in ('jump_bytes', 'page_changes_4k', 'generated_branches', 'mapped_bytes'):
            with self.subTest(name=name):
                records = copy.deepcopy(self.records)
                variants = {(v['test'], v['variant']): v for v in records if v['type'] == 'variant'}
                row = next(v for v in variants.values() if v['label'] == 'N=4096 S=64 P= 0 permuted')
                row['params'][name] += 1
                with self.assertRaisesRegex(checker.Failure, f'{name} .* construction gives'):
                    checker.check_t8_params(records, variants)

    def test_orders_must_differ(self):
        seq = self.row('N=4096 S=64 P= 0 sequential')
        self.row('N=4096 S=64 P= 0 permuted')['input_hash'] = seq['input_hash']
        with self.assertRaisesRegex(checker.Failure, 'have the same input'):
            checker.check_pair_inputs(self.records, self.variants)

    def test_half_skipped_pair(self):
        prm = self.row('N=32768 S=64 P= 0 permuted')['params']
        prm['skipped'], prm['reason'] = 1, 2
        with self.assertRaisesRegex(checker.Failure, 'numbered|partly skipped'):
            checker.check_structure(self.records)

    def test_test8_needs_revision_6(self):
        self.records[0]['revision'] = 5
        with self.assertRaisesRegex(checker.Failure, 'revision 6'):
            checker.check_structure(self.records)


if __name__ == '__main__':
    unittest.main()
