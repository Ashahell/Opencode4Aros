"""mklha output read back by libarchive (bsdtar), when it is installed."""
import os, shutil, subprocess, sys, tempfile, unittest

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


@unittest.skipUnless(shutil.which('bsdtar'), 'bsdtar not installed')
class MkLha(unittest.TestCase):
    def test_roundtrip(self):
        with tempfile.TemporaryDirectory() as d:
            files = []
            for name, data in (('a.txt', b'hello\n'), ('empty', b''), ('bin', bytes(range(256)) * 300)):
                p = os.path.join(d, name); open(p, 'wb').write(data); files.append(p)
            os.chmod(files[2], 0o755)
            out = os.path.join(d, 'x.lha')
            subprocess.run([sys.executable, os.path.join(ROOT, 'tools/lha/mklha.py'), out, '--root', 'Pkg', *files],
                           check=True, capture_output=True)
            x = os.path.join(d, 'x'); os.mkdir(x)
            subprocess.run(['bsdtar', '-xf', out, '-C', x], check=True)
            for p in files:
                self.assertEqual(open(os.path.join(x, 'Pkg', os.path.basename(p)), 'rb').read(), open(p, 'rb').read())
            self.assertTrue(os.stat(os.path.join(x, 'Pkg', 'bin')).st_mode & 0o100)

    def test_tree(self):
        with tempfile.TemporaryDirectory() as d:
            src = os.path.join(d, 'src'); os.makedirs(os.path.join(src, 'Catalogs', 'deutsch'))
            open(os.path.join(src, 'top'), 'wb').write(b'top\n')
            open(os.path.join(src, 'Catalogs', 'deutsch', 'x.catalog'), 'wb').write(b'nested\n')
            out = os.path.join(d, 't.lha')
            subprocess.run([sys.executable, os.path.join(ROOT, 'tools/lha/mklha.py'), out, '--root', 'OpenCode', '--tree', src],
                           check=True, capture_output=True)
            x = os.path.join(d, 'x'); os.mkdir(x)
            subprocess.run(['bsdtar', '-xf', out, '-C', x], check=True)
            self.assertEqual(open(os.path.join(x, 'OpenCode', 'top'), 'rb').read(), b'top\n')
            self.assertEqual(open(os.path.join(x, 'OpenCode', 'Catalogs', 'deutsch', 'x.catalog'), 'rb').read(), b'nested\n')

    def test_lh5(self):
        """-lh5- output read back by libarchive: text, one repeated byte, noise, empty."""
        import random
        r = random.Random(7)
        words = [b'aros ', b'code ', b'feed ', b'\n', b'library ', b'window ']
        data = {
            'text': b''.join(r.choice(words) for _ in range(60000)),
            'same': b'z' * 70000,
            'noise': bytes(r.getrandbits(8) for _ in range(3000)) * 4,
            'empty': b'',
        }
        with tempfile.TemporaryDirectory() as d:
            src = os.path.join(d, 'src'); os.mkdir(src)
            for k, v in data.items():
                open(os.path.join(src, k), 'wb').write(v)
            out = os.path.join(d, 'c.lha')
            subprocess.run([sys.executable, os.path.join(ROOT, 'tools/lha/mklha.py'), out, '--root', 'P', '--lh5', '--tree', src],
                           check=True, capture_output=True)
            self.assertIn(b'-lh5-', open(out, 'rb').read())
            x = os.path.join(d, 'x'); os.mkdir(x)
            subprocess.run(['bsdtar', '-xf', out, '-C', x], check=True)
            for k, v in data.items():
                self.assertEqual(open(os.path.join(x, 'P', k), 'rb').read(), v, k)


if __name__ == '__main__':
    unittest.main()
