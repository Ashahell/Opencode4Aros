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


if __name__ == '__main__':
    unittest.main()
