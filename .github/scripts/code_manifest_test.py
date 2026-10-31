#!/usr/bin/env python3
"""Real-binary provenance round trip and negative fixtures: BINARY."""
import copy
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True
import code_manifest
import check_export

BINARY = Path(sys.argv.pop(1)).resolve()


class ManifestTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.directory = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.directory.cleanup)
        cls.path = Path(cls.directory.name)
        cls.manifest = cls.path / 'code.json'
        cls.export = cls.path / 'run.jsonl'
        subprocess.run([sys.executable, str(Path(__file__).with_name('code_manifest.py')), str(BINARY),
                        '--output', str(cls.manifest), '--', '-t', '1', '--size', '1K', '--reps', '1',
                        '--json', str(cls.export)], check=True, capture_output=True)
        cls.records = check_export.load(cls.export)

    def test_round_trip(self):
        check_export.check_code_manifest(self.records, self.manifest, BINARY)
        symbols = json.loads(self.manifest.read_text())['symbols']
        self.assertTrue(all(s['size'] > 0 for s in symbols))
        self.assertEqual(sum(s['kernel'].startswith('leaf_') for s in symbols), 64)

    def test_changed_manifest(self):
        changed = self.path / 'changed.json'
        manifest = json.loads(self.manifest.read_text())
        manifest['symbols'][0]['size'] += 1
        changed.write_text(json.dumps(manifest))
        with self.assertRaisesRegex(check_export.Failure, 'manifest hash'):
            check_export.check_code_manifest(self.records, changed, BINARY)
        records = copy.deepcopy(self.records)
        records[0]['code_manifest_sha256'] = code_manifest.sha256(changed.read_bytes())
        with self.assertRaisesRegex(check_export.Failure, 'differs from final binary'):
            check_export.check_code_manifest(records, changed, BINARY)

    def test_changed_binary(self):
        changed = self.path / 'changed-binary'
        changed.write_bytes(BINARY.read_bytes() + b'changed')
        with self.assertRaisesRegex(check_export.Failure, 'differs from final binary'):
            check_export.check_code_manifest(self.records, self.manifest, changed)

    def test_output_alias(self):
        source = self.path / 'original-binary'
        source.write_bytes(BINARY.read_bytes())
        alias = self.path / 'alias'
        alias.hardlink_to(source)
        before = code_manifest.sha256(source.read_bytes())
        result = subprocess.run([sys.executable, str(Path(__file__).with_name('code_manifest.py')),
                                 str(source), '--output', str(alias)], capture_output=True, text=True)
        self.assertEqual(result.returncode, 1)
        self.assertIn('aliases the binary', result.stderr)
        self.assertEqual(code_manifest.sha256(source.read_bytes()), before)

    def test_invalid_environment_digest(self):
        path = self.path / 'invalid-env.jsonl'
        env = dict(os.environ, BRANCH_BENCH_BINARY_SHA256='0'*63+'\n',
                   BRANCH_BENCH_MANIFEST_SHA256='g'*64)
        subprocess.run([str(BINARY), '-t', '1', '--size', '1K', '--reps', '1',
                        '--json', str(path)], env=env, check=True, capture_output=True)
        meta = check_export.load(path)[0]
        self.assertIsNone(meta['binary_sha256'])
        self.assertIsNone(meta['code_manifest_sha256'])


if __name__ == '__main__':
    unittest.main()
