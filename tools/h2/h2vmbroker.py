#!/usr/bin/env python3
"""h2vmbroker.py - the host side of `h2dispatch.sh --vm LANE`: boots a VM lane on file requests.

Started by h2dispatch.sh (never by hand), unsandboxed, for the life of one run. The sandboxed
session only asks; the broker owns the lane. See docs/h2-vm-boot-broker.md.

  request  R/vm/req/<id>.json   written by the session (write <id>.json.tmp, then rename)
           {"id": "<id>", "lane": "l0025", "out": "build/m2/boot9", "reason": "...",
            "timeout": 3600, "pkg": "<path>", "paths": [...], "steps": [...]}
           out (required) is the runner's outdir; it, pkg and every entry of paths must resolve
           inside the clone R/ws/repo, out under H2_VM_OUTBASE. steps and reason are recorded only:
           the project's runner decides what a boot does.
  answer   R/vm/res/<id>/       status (booted|refused|timeout|stopped|failed), reason.txt,
           runner.log, stop.log, ledger.txt, ledger-new.txt, outdir.txt, out/ (the outdir) and,
           written last, rc (the runner's exit status; 3 for a refusal).

Each request, one at a time:
  1. checked: id, lane, paths, timeout; then the owner's grant (H2_VM_GRANT: "BOOTS GRANTED: N",
     "LANE: name") against the ledger (the larger of the broker's own copy and the real repo's);
     a refusal boots nothing and costs no boot.
  2. the clone is copied into a private snapshot the session cannot write; a symlink leading out
     of it, or a change to a pinned file (H2_VM_PIN, the runner always: it runs unsandboxed) is
     refused.
  3. the project's runner (H2_VM_RUNNER) runs on the snapshot as `bash RUNNER LANE OUTDIR`, with
     `make` routed back into the h2dispatch sandbox (the shim directory comes first in PATH), the
     ledger restored from the broker's private copy, and a wall-clock limit.
  4. the lane is stopped (H2_VM_STOP), the ledger's new lines are taken (and, unless --no-mirror,
     appended to the real repo's ledger) and the outdir is copied back as res/<id>/out.
On SIGTERM/SIGINT, or when h2dispatch goes away, a running boot is stopped the same way.
"""
import argparse
import hashlib
import json
import os
import re
import shutil
import signal
import subprocess
import sys
import time

ID_RE = re.compile(r'^[A-Za-z0-9_-]{1,64}$')
KEYS = {'id', 'lane', 'out', 'reason', 'timeout', 'pkg', 'paths', 'steps'}
MAX_REQ = 64 * 1024


class Stop(Exception):
    pass


def lines_of(path):
    if not os.path.lexists(path):
        return []
    if os.path.islink(path) or not os.path.isfile(path):
        raise RuntimeError(f'{path} is not a regular file')
    with open(path, encoding='utf-8', errors='replace') as f:
        return [l for l in f.read().splitlines() if l.strip()]


def sha256(path):
    if not os.path.lexists(path):
        return None
    if os.path.islink(path) or not os.path.isfile(path):
        return 'not-a-regular-file'
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for b in iter(lambda: f.read(1 << 16), b''):
            h.update(b)
    return h.hexdigest()


def under(path, root):
    path, root = os.path.realpath(path), os.path.realpath(root)
    return path == root or path.startswith(root + os.sep)


class Broker:
    def __init__(self, a):
        self.lane, self.root, self.priv, self.repo, self.shim, self.mirror = (
            a.lane, os.path.realpath(a.root), os.path.realpath(a.priv), os.path.realpath(a.repo),
            a.shim, not a.no_mirror)
        self.clone = os.path.join(self.root, 'ws', 'repo')
        e = os.environ
        self.runner = e.get('H2_VM_RUNNER', 'tests/aros/lane_run.sh')
        self.grant_file = e.get('H2_VM_GRANT', os.path.join(
            self.repo, 'Docs/Development/dispatch/m2_aros_opencode_prompt.md'))
        self.ledger = e.get('H2_VM_LEDGER', 'build/m2/boots.txt')
        self.outbase = e.get('H2_VM_OUTBASE', 'build/m2')
        self.state = e.get('H2_VM_STATE', 'build/m2/baseline.done').split()
        self.stop_cmd = e.get('H2_VM_STOP', f'systemctl --user stop {self.lane}-qemu')
        self.max_timeout = int(e.get('H2_VM_TIMEOUT', '3600'))
        pins = e.get('H2_VM_PIN', 'tests/aros/lane_run.sh Docs/Development/aros-env.sh').split()
        if self.runner not in pins:
            pins.append(self.runner)
        for rel in [self.runner, self.ledger, self.outbase] + pins + self.state:
            if rel.startswith('/') or '..' in rel.split('/'):
                raise SystemExit(f'h2vmbroker: {rel} must be a path inside the repo')
        self.log = open(os.path.join(self.priv, 'broker.log'), 'a', buffering=1)
        # taken before the session runs: the files that run unsandboxed, and the ledger state
        self.pins = {rel: sha256(os.path.join(self.clone, rel)) for rel in pins}
        if self.pins[self.runner] in (None, 'not-a-regular-file'):
            raise SystemExit(f'h2vmbroker: no runner {self.runner} in the clone')
        self.sdir = os.path.join(self.priv, 'state')
        os.makedirs(self.sdir)
        self.my_ledger = lines_of(os.path.join(self.clone, self.ledger))
        for rel in self.state:
            src = os.path.join(self.clone, rel)
            if os.path.isfile(src) and not os.path.islink(src):
                os.makedirs(os.path.dirname(os.path.join(self.sdir, rel)), exist_ok=True)
                shutil.copy2(src, os.path.join(self.sdir, rel))
        self.ppid = os.getppid()
        self.seen = {}
        self.proc = None
        self.cur = None
        self.n_req = self.n_boot = self.n_ref = 0
        self.launched = False

    def say(self, msg):
        self.log.write(f'{time.strftime("%Y-%m-%dT%H:%M:%S")} {msg}\n')

    # ---- the session's tree: every access is relative to R, opened without following links ----
    def dirfd(self, *parts, create=False):
        fd = os.open(self.root, os.O_RDONLY | os.O_DIRECTORY)
        for p in parts:
            try:
                if create:
                    try:
                        os.mkdir(p, 0o755, dir_fd=fd)
                    except FileExistsError:
                        pass
                nfd = os.open(p, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW, dir_fd=fd)
            finally:
                os.close(fd)
            fd = nfd
        return fd

    def read_req(self, name):
        fd = self.dirfd('vm', 'req')
        try:
            f = os.open(name, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK, dir_fd=fd)
        finally:
            os.close(fd)
        with os.fdopen(f, 'rb') as fh:
            if not os.path.isfile(f'/proc/self/fd/{fh.fileno()}'):
                raise ValueError('not a regular file')
            data = fh.read(MAX_REQ + 1)
        if len(data) > MAX_REQ:
            raise ValueError('request larger than 64 KiB')
        return json.loads(data)

    def publish(self, rid, src):
        """copy the private result dir src to R/vm/res/<rid>, rc last"""
        res = self.dirfd('vm', 'res', create=True)
        try:
            os.mkdir(rid, 0o755, dir_fd=res)
            d = os.open(rid, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW, dir_fd=res)
        finally:
            os.close(res)
        try:
            self.copy_in(src, d, skip='rc')
            if os.path.exists(os.path.join(src, 'rc')):
                self.copy_file(os.path.join(src, 'rc'), 'rc', d)
        finally:
            os.close(d)

    def copy_file(self, src, name, dfd):
        f = os.open(name, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW, 0o644, dir_fd=dfd)
        with os.fdopen(f, 'wb') as out, open(src, 'rb') as inp:
            shutil.copyfileobj(inp, out)

    def copy_in(self, src, dfd, skip=None):
        for e in sorted(os.scandir(src), key=lambda e: e.name):
            if e.name == skip or e.is_symlink():
                continue
            if e.is_dir():
                os.mkdir(e.name, 0o755, dir_fd=dfd)
                sub = os.open(e.name, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW, dir_fd=dfd)
                try:
                    self.copy_in(e.path, sub)
                finally:
                    os.close(sub)
            elif e.is_file():
                self.copy_file(e.path, e.name, dfd)

    # ---- the grant ----
    def grant(self):
        try:
            text = open(self.grant_file, encoding='utf-8', errors='replace').read()
        except OSError:
            text = ''
        g = re.search(r'^ *BOOTS GRANTED: *([0-9]+) *$', text, re.M)
        l = re.search(r'^ *LANE: *([a-z0-9]*) *$', text, re.M)
        return (int(g.group(1)) if g else 0), (l.group(1) if l else 'none')

    def used(self):
        real = lines_of(os.path.join(self.repo, self.ledger))
        return max(len(self.my_ledger), len(real)), len(real)

    # ---- one request ----
    def rel_in_clone(self, p, what):
        if not isinstance(p, str) or not p or '\0' in p:
            raise ValueError(f'{what} is not a path')
        full = p if p.startswith('/') else os.path.join(self.clone, p)
        if not under(full, self.clone):
            raise ValueError(f'{what} {p} is outside the clone {self.clone}')
        return os.path.relpath(os.path.realpath(full), os.path.realpath(self.clone))

    def check(self, rid, req):
        if not isinstance(req, dict):
            raise ValueError('a request is a JSON object')
        bad = set(req) - KEYS
        if bad:
            raise ValueError(f'unknown field(s) {sorted(bad)}')
        if req.get('id') != rid:
            raise ValueError(f'id {req.get("id")!r} does not match the file name {rid}.json')
        if req.get('lane') != self.lane:
            raise ValueError(f'lane {req.get("lane")!r}: this run boots only {self.lane}')
        out = self.rel_in_clone(req.get('out'), 'out')
        if not (out + '/').startswith(self.outbase.rstrip('/') + '/') or out == self.outbase.rstrip('/'):
            raise ValueError(f'out {req.get("out")} must be a directory under {self.outbase} in the clone')
        if 'pkg' in req:
            self.rel_in_clone(req['pkg'], 'pkg')
        paths = req.get('paths', [])
        if not isinstance(paths, list):
            raise ValueError('paths is a list')
        for p in paths:
            self.rel_in_clone(p, 'path')
        steps = req.get('steps', [])
        if not isinstance(steps, list) or not all(isinstance(s, str) for s in steps):
            raise ValueError('steps is a list of strings')
        t = req.get('timeout', self.max_timeout)
        if not isinstance(t, int) or isinstance(t, bool) or t < 1:
            raise ValueError('timeout is a positive integer (seconds)')
        return out, min(t, self.max_timeout)

    def snapshot(self, rid, out):
        top = os.path.join(self.priv, 'run', rid)
        snap = os.path.join(top, 'repo')
        os.makedirs(snap)
        r = subprocess.run(['cp', '-a', '--reflink=auto', self.clone + '/.', snap + '/'], capture_output=True, text=True)
        if r.returncode:
            raise ValueError(f'copying the clone failed: {r.stderr.strip()}')
        outside = []
        for d, dirs, files in os.walk(snap):
            for n in dirs + files:
                p = os.path.join(d, n)
                if os.path.islink(p) and not under(p, snap):
                    outside.append(os.path.relpath(p, snap))
        if outside:
            raise ValueError(f'symlink(s) leading out of the clone: {", ".join(sorted(outside)[:10])}')
        changed = [rel for rel, h in self.pins.items() if sha256(os.path.join(snap, rel)) != h]
        if changed:
            raise ValueError(f'pinned file(s) changed in the clone (they run unsandboxed): {", ".join(changed)}')
        # the broker's ledger state, not whatever the session left in its clone
        lp = os.path.join(snap, self.ledger)
        os.makedirs(os.path.dirname(lp), exist_ok=True)
        if os.path.lexists(lp):
            os.unlink(lp)
        if self.my_ledger:
            with open(lp, 'w') as f:
                f.write(''.join(l + '\n' for l in self.my_ledger))
        for rel in self.state:
            p, s = os.path.join(snap, rel), os.path.join(self.sdir, rel)
            if os.path.lexists(p):
                os.unlink(p)
            if os.path.exists(s):
                os.makedirs(os.path.dirname(p), exist_ok=True)
                shutil.copy2(s, p)
        if not under(os.path.join(snap, out), os.path.join(snap, self.outbase)):
            raise ValueError(f'out {out} leaves {self.outbase}')
        return top, snap

    def stop_lane(self, why, logf=None):
        r = subprocess.run(['sh', '-c', self.stop_cmd], capture_output=True, text=True, timeout=120)
        self.say(f'lane stopped ({why}): rc={r.returncode}')
        if logf:
            with open(logf, 'a') as f:
                f.write(f'{self.stop_cmd} ({why}) -> rc={r.returncode}\n{r.stdout}{r.stderr}')

    def kill_runner(self):
        p = self.proc
        if p is None or p.poll() is not None:
            return
        for sig, wait in ((signal.SIGTERM, 20), (signal.SIGKILL, 10)):
            try:
                os.killpg(p.pid, sig)
            except ProcessLookupError:
                return
            try:
                p.wait(wait)
                return
            except subprocess.TimeoutExpired:
                pass

    def handle(self, rid, req):
        self.n_req += 1
        work = os.path.join(self.priv, 'res', rid)
        os.makedirs(work)
        put = lambda n, s: open(os.path.join(work, n), 'w').write(s)
        put('request.json', json.dumps(req, indent=1) + '\n')
        try:
            out, timeout = self.check(rid, req)
            grant, auth = self.grant()
            used, real = self.used()
            if auth != self.lane or grant <= 0 or used >= grant:
                raise ValueError(f'no boots granted: lane={self.lane} authorized={auth} grant={grant} '
                                 f'used={used} (broker ledger {len(self.my_ledger)}, real ledger {real})')
            top, snap = self.snapshot(rid, out)
        except (ValueError, RuntimeError, OSError) as e:
            self.n_ref += 1
            self.say(f'{rid}: refused: {e}')
            put('status', 'refused\n'); put('reason.txt', f'{e}\n'); put('rc', '3\n')
            shutil.rmtree(os.path.join(self.priv, 'run', rid), ignore_errors=True)
            return work
        self.cur = (rid, work, top, snap, out)
        before = list(self.my_ledger)
        env = dict(os.environ, PATH=self.shim + ':' + os.environ.get('PATH', ''), LANE_KEEP='0',
                   H2_VM_SBX_ROOT=top)
        for k in [k for k in env if k.startswith('H2_VM_') and k != 'H2_VM_SBX_ROOT']:
            del env[k]
        self.say(f'{rid}: booting {self.lane} -> {out} (timeout {timeout} s): {req.get("reason", "")}')
        status, rc = 'failed', 99
        with open(os.path.join(work, 'runner.log'), 'w') as lg:
            self.launched = True
            self.proc = subprocess.Popen(['bash', os.path.join(snap, self.runner), self.lane, os.path.join(snap, out)],
                                         cwd=snap, env=env, stdin=subprocess.DEVNULL, stdout=lg,
                                         stderr=subprocess.STDOUT, start_new_session=True)
            t_end = time.time() + timeout
            try:
                while self.proc.poll() is None:
                    self.watch_parent()
                    if time.time() > t_end:
                        status = 'timeout'
                        lg.write(f'\nh2vmbroker: wall-clock limit {timeout} s reached; stopping the lane\n')
                        lg.flush()
                        self.kill_runner()
                        break
                    time.sleep(0.2)
                else:
                    rc = self.proc.returncode
                    status = 'booted' if rc == 0 else 'failed'
            except Stop:
                status = 'stopped'
                lg.write('\nh2vmbroker: the dispatch is stopping; stopping the lane\n')
                lg.flush()
                self.kill_runner()
                raise
            finally:
                if status in ('timeout', 'stopped'):
                    rc = self.proc.returncode if self.proc.returncode is not None else 99
                self.finish(status, rc, before)
        return work

    def finish(self, status, rc, before):
        rid, work, top, snap, out = self.cur
        self.cur, self.proc = None, None
        self.stop_lane(f'after request {rid}', os.path.join(work, 'stop.log'))
        put = lambda n, s: open(os.path.join(work, n), 'w').write(s)
        try:
            after = lines_of(os.path.join(snap, self.ledger))
        except RuntimeError as e:
            after, status = before, 'failed'
            put('reason.txt', f'{e}\n')
        new = after[len(before):] if after[:len(before)] == before else []
        if after[:len(before)] != before:
            put('reason.txt', 'the runner rewrote earlier ledger lines; the broker kept its own\n')
        if len(new) > 1:
            put('reason.txt', f'{len(new)} ledger lines for one request\n')
        self.my_ledger = before + new
        self.n_boot += len(new)
        if new and self.mirror:
            lp = os.path.join(self.repo, self.ledger)
            os.makedirs(os.path.dirname(lp), exist_ok=True)
            f = os.open(lp, os.O_WRONLY | os.O_APPEND | os.O_CREAT | os.O_NOFOLLOW, 0o644)
            with os.fdopen(f, 'a') as fh:
                fh.write(''.join(l + '\n' for l in new))
            self.say(f'{rid}: {len(new)} line(s) appended to the real ledger {lp}')
        put('ledger.txt', ''.join(l + '\n' for l in self.my_ledger))
        put('ledger-new.txt', ''.join(l + '\n' for l in new))
        od = os.path.join(snap, out)
        if os.path.isdir(od) and not os.path.islink(od):
            shutil.copytree(od, os.path.join(work, 'out'), symlinks=True)
            put('outdir.txt', ''.join(os.path.relpath(os.path.join(d, n), od) + '\n'
                                      for d, _, fs in sorted(os.walk(od)) for n in sorted(fs)))
        else:
            put('outdir.txt', '')
        put('status', status + '\n')
        put('rc', f'{rc}\n')
        self.say(f'{rid}: {status} rc={rc}, {len(new)} ledger line(s)')
        shutil.rmtree(top, ignore_errors=True)
        try:
            self.publish(rid, work)
        except OSError as e:
            self.say(f'{rid}: could not publish the result: {e}')

    def watch_parent(self):
        if os.getppid() != self.ppid:
            self.say('h2dispatch went away')
            raise Stop()

    def scan(self):
        try:
            fd = self.dirfd('vm', 'req')
        except OSError:
            return
        try:
            names = sorted(os.listdir(fd))
        finally:
            os.close(fd)
        for n in names:
            m = re.match(r'^(.*)\.json$', n)
            if not m:
                continue
            rid = m.group(1)
            st = self.seen.get(rid)
            if st == 'done':
                continue
            if not ID_RE.match(rid):
                self.seen[rid] = 'done'
                self.say(f'request file {n!r} ignored: an id is 1-64 of [A-Za-z0-9_-]')
                continue
            try:
                req = self.read_req(n)
            except (ValueError, OSError) as e:
                first = self.seen.setdefault(rid, time.time())
                if time.time() - first < 5:
                    continue
                req = {'unreadable': str(e)}
            self.seen[rid] = 'done'
            try:
                work = self.handle(rid, req)
            except FileExistsError:
                self.say(f'{rid}: a result for this id exists; ignored')
                continue
            if self.cur is None and not os.path.exists(os.path.join(self.root, 'vm', 'res', rid, 'rc')):
                try:
                    self.publish(rid, work)
                except OSError as e:
                    self.say(f'{rid}: could not publish the result: {e}')

    def run(self):
        open(os.path.join(self.priv, 'ready'), 'w').close()
        self.say(f'broker up: lane {self.lane}, runner {self.runner}, grant {self.grant_file}, '
                 f'ledger {self.ledger} ({len(self.my_ledger)} lines), mirror={self.mirror}')
        try:
            while True:
                self.watch_parent()
                self.scan()
                time.sleep(0.3)
        except Stop:
            pass
        finally:
            if self.launched:
                self.stop_lane('broker exit')
            mode = (f'appended to the real ledger {os.path.join(self.repo, self.ledger)}' if self.mirror else
                    f'NOT appended to the real ledger {os.path.join(self.repo, self.ledger)} '
                    f'(--vm-no-ledger-mirror): append the lines in vm/res/*/ledger-new.txt by hand, '
                    f'or the lane\'s next hand-run boot reports a ledger mismatch')
            with open(os.path.join(self.priv, 'summary.txt'), 'w') as f:
                f.write(f'vm: lane {self.lane}: {self.n_req} request(s), {self.n_boot} boot(s) '
                        f'(ledger lines), {self.n_ref} refused\n')
                f.write(f'vm: ledger lines {mode}\n' if self.n_boot else
                        'vm: no ledger lines were added\n')
                if not self.mirror:
                    f.write(f'vm: WARNING --vm-no-ledger-mirror: the real ledger was not written; '
                            f'{self.n_boot} boot(s) of this run are missing from it, and the next hand-run '
                            f'boot stops with "ledger mismatch" until they are appended\n')
            self.say('broker down')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--lane', required=True)
    ap.add_argument('--root', required=True)
    ap.add_argument('--priv', required=True)
    ap.add_argument('--repo', required=True)
    ap.add_argument('--shim', required=True)
    ap.add_argument('--no-mirror', action='store_true')
    b = Broker(ap.parse_args())

    def stop(*_):
        signal.signal(signal.SIGTERM, signal.SIG_IGN)
        signal.signal(signal.SIGINT, signal.SIG_IGN)
        raise Stop()
    signal.signal(signal.SIGTERM, stop)
    signal.signal(signal.SIGINT, stop)
    b.run()


if __name__ == '__main__':
    main()
