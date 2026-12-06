import copy
import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from package_looks import package


class PackageTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.src, self.dst = (Path(temp.name) / name for name in ('source', 'dest'))
        self.src.mkdir()
        image = b'sample image bytes'
        (self.src / 'one.jpg').write_bytes(image)
        self.row = dict(id='one', title='One', image='one.jpg', sha256=hashlib.sha256(image).hexdigest(),
                        review='approved', photographer='author', publisher='publisher', source='archive',
                        attribution='credit', description='', wearing='', styles=[], scenes=[], seasons=[],
                        items=[dict(id='item', name='Shirt', category='tops')], rights=dict(status='verified',
                        display='allow', web='deny', online='unknown', cache='allow', process='allow',
                        distribute='allow', evidence='license', territory='worldwide', expires='perpetual',
                        portraitEvidence='release'))

    def build(self, rows, schema=1):
        (self.src / 'manifest.json').write_text(json.dumps(dict(schemaVersion=schema, looks=rows)), encoding='utf-8')
        package(self.src, self.dst)

    def test_allowlist_and_revocation(self):
        (self.src / 'extra.jpg').write_bytes(b'private')
        self.build([self.row, dict(self.row, id='two', review='test', image='extra.jpg')])
        self.assertEqual({p.name for p in self.dst.iterdir()}, {'manifest.json', 'one.jpg'})
        self.assertEqual(json.loads((self.dst / 'manifest.json').read_text())['looks'], [self.row])
        self.build([dict(self.row, review='withdrawn')])
        self.assertFalse((self.dst / 'one.jpg').exists())
        self.build([])
        self.assertEqual(json.loads((self.dst / 'manifest.json').read_text())['looks'], [])

    def test_rights_gates(self):
        for field, bad in [('status', 'test'), ('display', 'unknown'), ('cache', 'deny'), ('process', 'deny'),
                           ('distribute', 'unknown'), ('online', True), ('web', ''), ('evidence', ''),
                           ('portraitEvidence', ' '), ('territory', None), ('expires', '2000-01-01'), ('expires', '2099-02-30')]:
            with self.subTest(field=field):
                with self.assertRaises(ValueError):
                    self.build([dict(self.row, rights=dict(self.row['rights'], **{field: bad}))])
                self.assertFalse(self.dst.exists())

    def test_paths_and_hash(self):
        for image in ('../one.jpg', '/one.jpg', 'C:/one.jpg', 'https://example.com/one.jpg', 'a\\one.jpg', 'CON.jpg', 'missing.jpg', 'manifest.json'):
            with self.subTest(image=image), self.assertRaises(ValueError):
                self.build([dict(self.row, image=image)])
        self.build([self.row])
        with self.assertRaises(ValueError):
            self.build([dict(self.row, sha256='0' * 64)])
        self.assertFalse(self.dst.exists())

    def test_link(self):
        target = self.src.parent / 'external'
        target.mkdir()
        (target / 'one.jpg').write_bytes((self.src / 'one.jpg').read_bytes())
        link = self.src / 'link'
        try:
            link.symlink_to(target, target_is_directory=True)
        except OSError:
            if sys.platform != 'win32':
                raise
            import subprocess
            subprocess.run(['cmd', '/c', 'mklink', '/J', str(link), str(target)], check=True, capture_output=True)
        with self.assertRaises(ValueError):
            self.build([dict(self.row, image='link/one.jpg')])

    def test_schema_and_ids(self):
        for version in ('1', 2, True):
            with self.subTest(version=version), self.assertRaises(ValueError):
                self.build([], version)
        with self.assertRaises(ValueError):
            self.build([self.row, dict(self.row, review='withdrawn')])
        row = copy.deepcopy(self.row)
        row['items'] *= 2
        with self.assertRaises(ValueError):
            self.build([row])


if __name__ == '__main__':
    unittest.main()
