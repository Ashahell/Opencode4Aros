#!/usr/bin/env python3
"""mklha.py - write an LHA archive (level 2 headers, method -lh0- = stored) for AROS releases.

  mklha.py OUT.lha [--root DIR] FILE...      files are stored as DIR/<basename>
  mklha.py OUT.lha [--root DIR] --tree SRC   every file under SRC, stored as DIR/<path below SRC>

Stored entries keep this dependency-free; any LhA/lha/xad unpacker on AROS reads them.
Verified with libarchive (bsdtar -tvf) and 7-Zip.
"""
import argparse, os, struct, sys, time


def crc16(data, crc=0):
    """CRC-16/ARC (poly 0xA001 reflected), as LHA uses for headers and data."""
    for b in data:
        crc ^= b
        for _ in range(8):
            crc = (crc >> 1) ^ 0xA001 if crc & 1 else crc >> 1
    return crc


def ext(kind, data):
    return struct.pack('<HB', 3 + len(data), kind) + data


def entry(name, data, mtime, root, mode):
    exts = ext(0x00, b'\0\0')                                   # common header: header CRC, patched below
    exts += ext(0x01, name.encode('latin-1'))                   # file name
    if root:
        exts += ext(0x02, root.replace('/', '\xff').encode('latin-1') + b'\xff')  # directory, 0xFF separated
    exts += ext(0x50, struct.pack('<H', 0o100000 | (mode & 0o777)))  # UNIX permissions
    exts += struct.pack('<H', 0)                                # end of extended headers
    fixed = struct.pack('<H5sIIIBBHB', 0, b'-lh0-', len(data), len(data), int(mtime), 0x20, 2,
                        crc16(data), ord('U'))
    hdr = bytearray(fixed) + exts        # the first extended header's size field starts exts
    struct.pack_into('<H', hdr, 0, len(hdr))                    # total header size
    common = len(fixed) + 3                                     # offset of the common header's CRC field
    struct.pack_into('<H', hdr, common, crc16(bytes(hdr)))
    return bytes(hdr) + data


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('out')
    ap.add_argument('--root', default='')
    ap.add_argument('--tree', default='')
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
            f.write(entry(os.path.basename(p), data, os.path.getmtime(p), root, os.stat(p).st_mode))
        f.write(b'\0')
    print(f'{a.out}: {len(items)} file(s), {os.path.getsize(a.out)} bytes')


if __name__ == '__main__':
    main()
