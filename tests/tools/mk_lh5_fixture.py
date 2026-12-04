#!/usr/bin/env python3
"""Write tests/fixtures/update/lh5.lha: files from a fixed generator, packed with mklha --lh5.
tests/unit/test_update.c builds the same bytes (lh5_gen) and compares them with what
oc_lha_unpack() gives back.

  words  300000 bytes of words picked by an LCG (several -lh5- blocks)
  same   100000 x 'a' (one-symbol tables)
  noise  5000 LCG bytes, then three copies with every 97th byte changed (far matches)
  tiny   "hello\\n" (stored: it does not get smaller)
  empty  0 bytes
"""
import os, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
WORDS = [b'aros ', b'open ', b'code ', b'update ', b'feed ', b'signed ', b'the ', b'a ', b'of ', b'\n',
         b'library ', b'task ', b'port ', b'window ', b'zune ', b'curl ']


def lcg(x):
    return (x * 1103515245 + 12345) & 0x7fffffff


def gen(name):
    x = 1
    out = bytearray()
    if name == 'words':
        while len(out) < 300000:
            x = lcg(x)
            out += WORDS[(x >> 16) & 15]
        return bytes(out[:300000])
    if name == 'same':
        return b'a' * 100000
    if name == 'noise':
        for _ in range(5000):
            x = lcg(x)
            out.append((x >> 16) & 0xff)
        base = bytes(out)
        for k in range(3):
            c = bytearray(base)
            for i in range(k, len(c), 97):
                c[i] ^= 0x55
            out += c
        return bytes(out)
    if name == 'tiny':
        return b'hello\n'
    return b''


def main():
    out = os.path.join(ROOT, 'tests', 'fixtures', 'update', 'lh5.lha')
    with tempfile.TemporaryDirectory() as d:
        for n in ('words', 'same', 'noise', 'tiny', 'empty'):
            with open(os.path.join(d, n), 'wb') as f:
                f.write(gen(n))
            os.utime(os.path.join(d, n), (1764806400, 1764806400))
        subprocess.run([sys.executable, os.path.join(ROOT, 'tools', 'lha', 'mklha.py'), out, '--root', 'Pkg',
                        '--lh5', '--tree', d], check=True)


if __name__ == '__main__':
    main()
