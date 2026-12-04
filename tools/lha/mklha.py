#!/usr/bin/env python3
"""mklha.py - write an LHA archive (level 2 headers) for AROS releases.

  mklha.py OUT.lha [--root DIR] [--lh5] FILE...      files are stored as DIR/<basename>
  mklha.py OUT.lha [--root DIR] [--lh5] --tree SRC   every file under SRC, as DIR/<path below SRC>

Without --lh5 entries are stored (-lh0-). With --lh5 each file is compressed (-lh5-, 8 KB
window) by tools/lha/lh5enc.c, built into build/host/lh5enc when it is missing or older than
its source; a file that does not get smaller is stored. Any LhA/lha/xad unpacker on AROS reads
both, and so does OCUpdate. Verified with libarchive (bsdtar) and 7-Zip.
"""
import argparse, os, struct, subprocess, sys, time

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
ENC_SRC = os.path.join(ROOT, 'tools', 'lha', 'lh5enc.c')
ENC = os.path.join(ROOT, 'build', 'host', 'lh5enc')

_T = []
for _i in range(256):
    _c = _i
    for _ in range(8):
        _c = (_c >> 1) ^ 0xA001 if _c & 1 else _c >> 1
    _T.append(_c)


def crc16(data, crc=0):
    """CRC-16/ARC (poly 0xA001 reflected), as LHA uses for headers and data."""
    t = _T
    for b in data:
        crc = (crc >> 8) ^ t[(crc ^ b) & 0xff]
    return crc


def encoder():
    if not os.path.exists(ENC) or os.path.getmtime(ENC) < os.path.getmtime(ENC_SRC):
        os.makedirs(os.path.dirname(ENC), exist_ok=True)
        subprocess.run([os.environ.get('CC', 'cc'), '-O2', '-o', ENC, ENC_SRC], check=True)
    return ENC


def lh5(data):
    return subprocess.run([encoder()], input=data, stdout=subprocess.PIPE, check=True).stdout


def ext(kind, data):
    return struct.pack('<HB', 3 + len(data), kind) + data


def entry(name, data, mtime, root, mode, compress=False):
    exts = ext(0x00, b'\0\0')                                   # common header: header CRC, patched below
    exts += ext(0x01, name.encode('latin-1'))                   # file name
    if root:
        exts += ext(0x02, root.replace('/', '\xff').encode('latin-1') + b'\xff')  # directory, 0xFF separated
    exts += ext(0x50, struct.pack('<H', 0o100000 | (mode & 0o777)))  # UNIX permissions
    exts += struct.pack('<H', 0)                                # end of extended headers
    method, body = b'-lh0-', data
    if compress and data:
        packed = lh5(data)
        if len(packed) < len(data):
            method, body = b'-lh5-', packed
    fixed = struct.pack('<H5sIIIBBHB', 0, method, len(body), len(data), int(mtime), 0x20, 2,
                        crc16(data), ord('U'))
    hdr = bytearray(fixed) + exts        # the first extended header's size field starts exts
    struct.pack_into('<H', hdr, 0, len(hdr))                    # total header size
    common = len(fixed) + 3                                     # offset of the common header's CRC field
    struct.pack_into('<H', hdr, common, crc16(bytes(hdr)))
    return bytes(hdr) + body


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('out')
    ap.add_argument('--root', default='')
    ap.add_argument('--tree', default='')
    ap.add_argument('--lh5', action='store_true', help='compress (-lh5-)')
    ap.add_argument('files', nargs='*')
    a = ap.parse_args()
    items = [(p, a.root) for p in a.files]
    if a.tree:
        for d, dirs, names in os.walk(a.tree):
            dirs.sort()
            rel = os.path.relpath(d, a.tree)
            sub = '/'.join(x for x in (a.root, '' if rel == '.' else rel) if x)
            items += [(os.path.join(d, n), sub) for n in sorted(names)]
    if not items:
        ap.error('no files')
    with open(a.out, 'wb') as f:
        for p, root in items:
            data = open(p, 'rb').read()
            f.write(entry(os.path.basename(p), data, os.path.getmtime(p), root, os.stat(p).st_mode, a.lh5))
        f.write(b'\0')
    print(f'{a.out}: {len(items)} file(s), {os.path.getsize(a.out)} bytes')


if __name__ == '__main__':
    main()
