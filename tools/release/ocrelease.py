#!/usr/bin/env python3
"""ocrelease.py - release archives and signed update feeds for OpenCode on AROS.

  ocrelease.py keygen [--key K]                 new Ed25519 release key (mode 600), prints the public key
  ocrelease.py pubkey [--key K] [--header H]    public key as hex, or as a C header for the app
  ocrelease.py package APPDIR OUT.lha           the app folder as an LHA archive (-lh5-) under OpenCode/
  ocrelease.py feed --channel C --target T --version V --url U --archive A [--notes F]
                    [--upstream-version V] [--host-min V] [--host-max V] [--date D] [--key K] [-o OUT]
  ocrelease.py verify FEED --pub HEX [--archive A]

The key is a 32-byte seed in hex, kept outside the repository (default
~/.config/opencode-aros/release-ed25519.key). The signature covers message(feed) below; the C
side (ocore/src/oc_update.c, oc_update_message) builds the same bytes.
"""
import argparse, datetime, hashlib, json, os, subprocess, sys

from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey, Ed25519PublicKey
from cryptography.hazmat.primitives import serialization

KEY = os.path.expanduser('~/.config/opencode-aros/release-ed25519.key')
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
FIELDS = ('channel', 'target', 'version', 'upstream_version', 'host_min', 'host_max', 'url', 'sha512', 'size', 'date')


def message(feed):
    """The signed bytes: a header line, then name=value lines; notes enter as their SHA-512."""
    out = 'opencode-aros-update/1\n'
    for k in FIELDS:
        v = str(feed.get(k, ''))
        if '\n' in v or '\r' in v:
            raise ValueError(f'{k} holds a line break')
        out += f'{k}={v}\n'
    out += 'notes_sha512=' + hashlib.sha512(feed.get('notes', '').encode()).hexdigest() + '\n'
    return out.encode()


def load_key(path):
    seed = bytes.fromhex(open(path).read().strip())
    if len(seed) != 32:
        sys.exit(f'{path}: not a 32-byte seed')
    return Ed25519PrivateKey.from_private_bytes(seed)


def pub_hex(k):
    return k.public_key().public_bytes(serialization.Encoding.Raw, serialization.PublicFormat.Raw).hex()


def sha512_file(p):
    h = hashlib.sha512()
    with open(p, 'rb') as f:
        for b in iter(lambda: f.read(1 << 16), b''):
            h.update(b)
    return h.hexdigest()


def cmd_keygen(a):
    if os.path.exists(a.key):
        sys.exit(f'{a.key} exists; not replaced')
    os.makedirs(os.path.dirname(a.key), mode=0o700, exist_ok=True)
    k = Ed25519PrivateKey.generate()
    seed = k.private_bytes(serialization.Encoding.Raw, serialization.PrivateFormat.Raw, serialization.NoEncryption())
    fd = os.open(a.key, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
    os.write(fd, (seed.hex() + '\n').encode())
    os.close(fd)
    print(pub_hex(k))


def cmd_pubkey(a):
    h = pub_hex(load_key(a.key))
    if not a.header:
        print(h)
        return
    b = bytes.fromhex(h)
    rows = ',\n'.join('    ' + ', '.join(f'0x{x:02x}' for x in b[i:i + 8]) for i in range(0, 32, 8))
    open(a.header, 'w').write(
        '/* Public half of the release signing key (tools/release/ocrelease.py pubkey --header). */\n'
        '#ifndef OC_UPDATE_KEY_H\n#define OC_UPDATE_KEY_H\n'
        f'static const unsigned char oc_update_pubkey[32] = {{\n{rows}\n}};\n#endif\n')
    print(f'{a.header}: {h}')


def cmd_package(a):
    subprocess.run([sys.executable, os.path.join(ROOT, 'tools/lha/mklha.py'), a.out, '--root', 'OpenCode',
                    '--lh5', '--tree', a.appdir], check=True)


def cmd_feed(a):
    feed = {
        'channel': a.channel, 'target': a.target, 'version': a.version,
        'upstream_version': a.upstream_version, 'host_min': a.host_min, 'host_max': a.host_max,
        'url': a.url, 'sha512': sha512_file(a.archive), 'size': os.path.getsize(a.archive),
        'date': a.date or datetime.datetime.now(datetime.timezone.utc).strftime('%Y-%m-%dT%H:%M:%SZ'),
        'notes': open(a.notes).read() if a.notes else '',
    }
    feed['sig'] = load_key(a.key).sign(message(feed)).hex()
    text = json.dumps(feed, indent=2) + '\n'
    if a.o:
        open(a.o, 'w').write(text)
        print(f'{a.o}: {a.channel}/{a.target} {a.version}')
    else:
        sys.stdout.write(text)


def cmd_verify(a):
    feed = json.load(open(a.feed))
    try:
        Ed25519PublicKey.from_public_bytes(bytes.fromhex(a.pub)).verify(bytes.fromhex(feed['sig']), message(feed))
    except Exception as e:
        sys.exit(f'FAIL signature: {e!r}')
    if a.archive:
        if os.path.getsize(a.archive) != int(feed['size']) or sha512_file(a.archive) != feed['sha512']:
            sys.exit('FAIL archive: size or SHA-512 differs')
    print(f"PASS feed {feed['channel']}/{feed['target']} {feed['version']}")


def main():
    ap = argparse.ArgumentParser()
    sp = ap.add_subparsers(dest='cmd', required=True)
    p = sp.add_parser('keygen'); p.add_argument('--key', default=KEY); p.set_defaults(f=cmd_keygen)
    p = sp.add_parser('pubkey'); p.add_argument('--key', default=KEY); p.add_argument('--header'); p.set_defaults(f=cmd_pubkey)
    p = sp.add_parser('package'); p.add_argument('appdir'); p.add_argument('out'); p.set_defaults(f=cmd_package)
    p = sp.add_parser('feed')
    for o in ('channel', 'target', 'version', 'url', 'archive'):
        p.add_argument('--' + o, required=True)
    for o in ('upstream-version', 'host-min', 'host-max', 'date', 'notes'):
        p.add_argument('--' + o, default='')
    p.add_argument('--key', default=KEY); p.add_argument('-o'); p.set_defaults(f=cmd_feed)
    p = sp.add_parser('verify'); p.add_argument('feed'); p.add_argument('--pub', required=True)
    p.add_argument('--archive'); p.set_defaults(f=cmd_verify)
    a = ap.parse_args()
    a.f(a)


if __name__ == '__main__':
    main()
