#!/usr/bin/env python3
"""Negative integrity checks using the retained example exports (revisions 4-6
and the revision-8 Tests 7-8 example)."""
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

    def test_missing_or_extra_counter_keys(self):
        """Omitted raw counts must not hide forged scaled counts."""
        cases = (('trial', 'raw_counts', checker.check_trials),
                 ('trial', 'counts', checker.check_trials),
                 ('pair', 'delta', checker.check_pairs))
        for kind, field, check in cases:
            for change in ('empty', 'missing', 'extra'):
                with self.subTest(field=field, change=change):
                    records = copy.deepcopy(self.records)
                    record = next(r for r in records if r['type'] == kind)
                    if change == 'empty':
                        record[field] = {}
                    elif change == 'missing':
                        del record[field]['misses']
                    else:
                        record[field]['invented'] = None
                    with self.assertRaisesRegex(checker.Failure, f'{field} has counters'):
                        check(records)

    def test_hidden_summary_lines(self):
        """A pair cannot say that its ratio or cost line was not printed."""
        examples = [self.records, *(checker.load(ROOT / f'examples/{name}.jsonl') for name in
                                    ('i5-8350U-test7-standard', 'i5-8350U-test8-standard',
                                     'ryzen-9600x-layouts-quick'))]
        for original in examples:
            checker.check_pairs(original)
            first = {p['test']: p['pair'] for p in reversed(original) if p['type'] == 'pair'}
            for test, pair in first.items():
                for field, value in (('ratio_label', None), ('ratio_label', 'Speedup'), ('cost_shown', None)):
                    with self.subTest(test=test, field=field, value=value):
                        records = copy.deepcopy(original)
                        p = next(p for p in records if p['type'] == 'pair' and p['pair'] == pair)
                        p[field] = not p[field] if field == 'cost_shown' else value
                        with self.assertRaisesRegex(checker.Failure, field.replace('_', '.')):
                            checker.check_pairs(records)

    def test_cost_shown_is_a_boolean(self):
        next(p for p in self.records if p['type'] == 'pair' and p['cost_shown'])['cost_shown'] = 1
        with self.assertRaisesRegex(checker.Failure, 'cost_shown 1, want True'):
            checker.check_pairs(self.records)

    def test_cost_line_follows_the_counters(self):
        """Without counts there is no cost line, and none may be claimed."""
        for t in (t for t in self.records if t['type'] == 'trial'):
            t['perf_status'] = 'unavailable'
        for p in (p for p in self.records if p['type'] == 'pair'):
            p.update(valid=0, cost_status='unavailable', effective_cost=None, cost_shown=False,
                     delta=dict.fromkeys(p['delta']))
        checker.check_pairs(self.records)
        next(p for p in self.records if p['type'] == 'pair')['cost_shown'] = True
        with self.assertRaisesRegex(checker.Failure, 'cost_shown'):
            checker.check_pairs(self.records)

    def bias_rows(self):
        return {(v['test'], v['variant']): v for v in self.records
                if v['type'] == 'variant' and v['test'] == 2}

    def test_forged_bias_labels(self):
        """0/0 satisfies any ratio, so labels must be the fixed ones."""
        variants = self.bias_rows()
        checker.check_bias(variants)
        for bias in ('0/0', '2/32', '-1/-16'):
            with self.subTest(bias=bias):
                forged = copy.deepcopy(variants)
                for k in range(3):
                    row = forged[(2, k)]
                    row['label'] = ' '.join([bias] + row['label'].split()[1:])
                with self.assertRaisesRegex(checker.Failure, 'unexpected label'):
                    checker.check_bias(forged)

    def test_swapped_bias_labels(self):
        variants = self.bias_rows()
        a, b = variants[(2, 1)], variants[(2, 2)]
        a['label'], b['label'] = b['label'], a['label']
        with self.assertRaisesRegex(checker.Failure, 'unexpected label'):
            checker.check_bias(variants)

    def test_false_bias_count(self):
        variants = self.bias_rows()
        for k in range(3):
            variants[(2, k)]['cond_true'] += 1
        with self.assertRaisesRegex(checker.Failure, 'is not 1/16'):
            checker.check_bias(variants)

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

    def test_missing_kernel_backend(self):
        for value in (None, 'avx'):
            with self.subTest(value=value):
                records = copy.deepcopy(self.records)
                records[0]['kernel_backend'] = value
                if value is None:
                    del records[0]['kernel_backend']
                self.reject_structure(records, 'kernel_backend')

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
        gone = self.last_geometry(rows, kinds)
        stay = {r['variant'] for r in rows} - gone
        renumber = {old: new for new, old in enumerate(sorted(stay) + sorted(gone))}
        out = [r for r in records if not self.belongs_to(r, gone)]
        self.renumber_variants([r for r in out if r.get('test') == 7], renumber)
        self.mark_skipped(r for r in rows if r['variant'] >= len(stay))
        self.renumber_sequences(out)
        return out

    @staticmethod
    def mark_skipped(rows):
        for r in rows:
            r.update(kernel=None, work=0)
            r['params'].update(skipped=1, reason=2, entry=0)

    @staticmethod
    def last_geometry(rows, kinds):
        """The variants of these kinds with the last row's N, P and S."""
        def geometry(row):
            return [row['params'][key] for key in ('N', 'placement', 'spacing')]
        last = geometry(max(rows, key=lambda r: r['variant']))
        return {r['variant'] for r in rows if r['params']['kind'] in kinds and geometry(r) == last}

    @staticmethod
    def belongs_to(record, variants):
        """Whether a record is a trial or the pair of these Test 7 variants."""
        return record['type'] in ('trial', 'pair') and record['test'] == 7 and (
            record.get('variant') in variants or record.get('a') in variants)

    @staticmethod
    def renumber_variants(records, renumber):
        for r in records:
            r.update({key: renumber[r[key]] for key in ('variant', 'a', 'b') if key in r})

    @staticmethod
    def renumber_sequences(records):
        """Numbers the trials and pairs from 0 again, in their order."""
        pairs = [r for r in records if r['type'] == 'pair']
        ids = {r['pair']: n for n, r in enumerate(pairs)}
        for r in pairs:
            r['pair'] = ids[r['pair']]
        for seq, t in enumerate(r for r in records if r['type'] == 'trial'):
            t.update(seq=seq, pair=ids.get(t['pair'], t['pair']))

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


class ReplicationTests(unittest.TestCase):
    """Revision 8 replica rejections, on the quick-profile Tests 7-8 example."""

    EXAMPLE = 'examples/ryzen-9600x-layouts-quick'

    def setUp(self):
        self.records = checker.load(ROOT / f'{self.EXAMPLE}.jsonl')
        self.variants = {(v['test'], v['variant']): v for v in self.records if v['type'] == 'variant'}
        self.text = (ROOT / f'{self.EXAMPLE}.md').read_text()

    def row(self, label):
        return next(v for v in self.variants.values() if v['label'] == label)

    def test_example_passes(self):
        checker.check_structure(self.records)
        checker.check_pairs(self.records)
        checker.check_t7_params(self.records, self.variants)
        checker.check_t8_params(self.records, self.variants)
        checker.check_layout_replication(self.records, self.variants, 7)
        checker.check_layout_replication(self.records, self.variants, 8)
        checker.check_report(self.records, self.variants, ROOT / f'{self.EXAMPLE}.md')

    def reject_replication(self, test, message):
        with self.assertRaisesRegex(checker.Failure, message):
            checker.check_layout_replication(self.records, self.variants, test)

    def test_relabelled_ratio(self):
        pair = next(p for p in self.records if p['type'] == 'pair' and p['test'] == 7)
        pair['ratio_label'] = 'N=64 S=64 P=0: taken vs jump'
        self.reject_replication(7, 'geometry gives')

    def test_interleaved_pairs(self):
        trials = sorted((t for t in self.records if t['type'] == 'trial' and t['test'] == 8),
                        key=lambda t: t['seq'])
        x, y = trials[0]['pair'], next(t['pair'] for t in trials if t['pair'] != trials[0]['pair'])
        last_x = max((t for t in trials if t['pair'] == x), key=lambda t: t['seq'])
        last_y = max((t for t in trials if t['pair'] == y), key=lambda t: t['seq'])
        last_x['seq'], last_y['seq'] = last_y['seq'], last_x['seq']
        self.reject_replication(8, 'interleaved')

    def test_duplicated_entry(self):
        r0 = self.row('N= 64 S= 8 P= 0 taken r0')['params']['entry']
        self.row('N= 64 S= 8 P= 0 taken r1')['params']['entry'] = r0
        self.reject_replication(7, 'share an entry address')

    def test_page_offset_differs(self):
        self.row('N=4096 S=64 P= 0 permuted r1')['params']['entry'] += 64
        self.reject_replication(8, 'differ in page offset')

    def test_static_parameters_differ(self):
        self.row('N= 64 S=64 P= 0 fill r1')['params']['cross64_sites'] += 1
        self.reject_replication(7, 'static parameters')

    def test_mapping_order_not_replica_major(self):
        a = self.row('N= 64 S= 8 P= 0 jump r1')['params']
        b = self.row('N= 64 S= 8 P= 0 taken r0')['params']
        a['mapping_order'], b['mapping_order'] = b['mapping_order'], a['mapping_order']
        self.reject_replication(7, 'mapping order')

    def test_missing_replica(self):
        missing = self.row('N=4096 S=64 P= 0 permuted r1')
        self.records.remove(missing)
        with self.assertRaisesRegex(checker.Failure, 'variant set'):
            checker.check_structure(self.records)

    def test_measurement_order(self):
        # Swap the trial positions of the first two replica-0 pairs of Test 7.
        trials = [t for t in self.records if t['type'] == 'trial' and t['test'] == 7]
        first = sorted({t['pair'] for t in trials}, key=lambda p: min(t['seq'] for t in trials if t['pair'] == p))
        a = sorted((t for t in trials if t['pair'] == first[0]), key=lambda t: t['seq'])
        b = sorted((t for t in trials if t['pair'] == first[1]), key=lambda t: t['seq'])
        for x, y in zip(a, b):
            x['seq'], y['seq'] = y['seq'], x['seq']
        self.reject_replication(7, 'alternating grid order')

    def test_thresholds_in_meta(self):
        self.records[0]['replica_spread_limit'] = 1.5
        with self.assertRaisesRegex(checker.Failure, 'replica thresholds'):
            checker.check_structure(self.records)

    def reject_report(self, text, message):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'report.md'
            path.write_text(text)
            with self.assertRaisesRegex(checker.Failure, message):
                checker.check_report(self.records, self.variants, path)

    def test_changed_replica_summary_cell(self):
        lines = self.text.split('\n')
        i = next(k for k, line in enumerate(lines) if line.startswith('| N= 64 S=64 P= 0 jump | jump |'))
        cols = lines[i].split('|')
        cols[9] = ' 9.999 '   # Min
        lines[i] = '|'.join(cols)
        self.reject_report('\n'.join(lines), 'curve N= 64 S=64 P= 0 jump: Min')

    def test_changed_ratio_median(self):
        line = next(x for x in self.text.splitlines() if x.startswith('**N=64 S=64 P=0: taken vs jump:**'))
        self.reject_report(self.text.replace(line, line.replace('× (median', '1× (median', 1)),
                           'summary lines differ')

    def test_replica_rows_are_listed(self):
        line = next(x for x in self.text.splitlines() if x.startswith('| N= 64 S= 8 P= 0 fill r1 |'))
        self.reject_report(self.text.replace(line + '\n', ''), 'report row labels differ')


if __name__ == '__main__':
    unittest.main()
