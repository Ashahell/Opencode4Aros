#!/usr/bin/env python3
"""record.py - record real OpenCode server traffic as replay cassettes for tests/fixtures.

Starts a throwaway `opencode serve` on 127.0.0.1 with its own HOME, XDG dirs and a small
git project (so nothing from the developer's own setup leaks into the fixtures), then:
  * calls every side-effect-free GET without required parameters (from openapi.json),
  * runs a small scenario: create a session and a pty, read them back, remove them,
  * captures /api/event (SSE) for the whole run.
Writes cassettes in upstream @opencode/http-recorder format (version 1, interactions of
request/response with string bodies). The temp root is rewritten to /home/user and the
password is never stored.

  record.py SPEC OUTDIR [--name NAME] [--opencode opencode]
"""
import argparse, base64, json, os, re, secrets, shutil, socket, subprocess, sys, tempfile, threading, time
import urllib.request, urllib.error

SKIP = {'event.subscribe', 'experimental.machine.link', 'experimental.browser.tunnel', 'fs.read',
        'experimental.session.log'}


def free_port():
    s = socket.socket(); s.bind(('127.0.0.1', 0)); p = s.getsockname()[1]; s.close(); return p


class Server:
    def __init__(self, exe):
        self.root = tempfile.mkdtemp(prefix='ocrec-')
        self.home = os.path.join(self.root, 'home')
        self.project = os.path.join(self.home, 'project')
        os.makedirs(self.project)
        with open(os.path.join(self.project, 'README.md'), 'w') as f:
            f.write('# demo\n\nA tiny project for recorded fixtures.\n')
        env = dict(PATH=os.environ['PATH'], HOME=self.home, LANG='C.UTF-8',
                   XDG_CONFIG_HOME=self.home + '/.config', XDG_DATA_HOME=self.home + '/.local/share',
                   XDG_STATE_HOME=self.home + '/.local/state', XDG_CACHE_HOME=self.home + '/.cache',
                   GIT_AUTHOR_NAME='demo', GIT_AUTHOR_EMAIL='demo@example.invalid',
                   GIT_COMMITTER_NAME='demo', GIT_COMMITTER_EMAIL='demo@example.invalid')
        subprocess.run(['git', 'init', '-q', '-b', 'main'], cwd=self.project, env=env, check=True)
        subprocess.run(['git', 'add', '.'], cwd=self.project, env=env, check=True)
        subprocess.run(['git', 'commit', '-qm', 'init'], cwd=self.project, env=env, check=True)
        self.password = secrets.token_urlsafe(18)
        self.port = free_port()
        env['OPENCODE_PASSWORD'] = self.password
        self.log = open(os.path.join(self.root, 'serve.log'), 'w')
        self.proc = subprocess.Popen([exe, 'serve', '--hostname', '127.0.0.1', '--port', str(self.port)],
                                     cwd=self.project, env=env, stdout=self.log, stderr=subprocess.STDOUT,
                                     start_new_session=True)
        self.base = f'http://127.0.0.1:{self.port}'
        auth = base64.b64encode(f'opencode:{self.password}'.encode()).decode()
        self.headers = {'authorization': 'Basic ' + auth, 'x-opencode-ticket': '1'}
        for _ in range(600):
            try:
                urllib.request.urlopen(urllib.request.Request(self.base + '/', headers=self.headers), timeout=2)
                return
            except urllib.error.HTTPError:
                return                     # any HTTP answer means it is up
            except Exception:
                time.sleep(0.1)
        self.stop()
        raise SystemExit('server did not start')

    def stop(self):
        import signal
        try:
            os.killpg(self.proc.pid, signal.SIGTERM)      # the launcher's children too
            self.proc.wait(10)
        except (ProcessLookupError, subprocess.TimeoutExpired):
            try:
                os.killpg(self.proc.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
        self.log.close()
        shutil.rmtree(self.root, ignore_errors=True)


class Recorder:
    def __init__(self, srv):
        self.srv, self.items, self.lock = srv, [], threading.Lock()

    def scrub(self, text):
        text = text.replace(self.srv.root + '/home', '/home/user').replace(self.srv.root, '/tmp/ocrec')
        text = text.replace(self.srv.password, 'REDACTED')
        # the recording machine's identity stays out of the fixtures
        u = os.uname()
        text = text.replace(u.release, '6.0.0-generic').replace(u.nodename, 'buildhost')
        return re.sub(r'127\.0\.0\.1:%d' % self.srv.port, '127.0.0.1:4096', text)

    def call(self, method, path, body=None, timeout=20):
        data = json.dumps(body).encode() if body is not None else None
        h = dict(self.srv.headers)
        if data is not None:
            h['content-type'] = 'application/json'
        req = urllib.request.Request(self.srv.base + path, data=data, method=method, headers=h)
        try:
            with urllib.request.urlopen(req, timeout=timeout) as r:
                status, rh, raw = r.status, dict(r.headers), r.read()
        except urllib.error.HTTPError as e:
            status, rh, raw = e.code, dict(e.headers), e.read()
        except Exception as e:
            print(f'  skip {method} {path}: {e}')
            return None, None
        text = raw.decode('utf-8', 'replace')
        ct = rh.get('content-type') or rh.get('Content-Type') or ''
        self.add(method, path, body, status, ct, text)
        try:
            return status, json.loads(text) if 'json' in ct and text else None
        except ValueError:
            return status, None

    def add(self, method, path, body, status, ct, text):
        with self.lock:
            self.items.append({
                'transport': 'http',
                'request': {'method': method, 'url': 'http://127.0.0.1:4096' + self.scrub(path),
                            'headers': {'content-type': 'application/json'} if body is not None else {},
                            'body': self.scrub(json.dumps(body)) if body is not None else ''},
                'response': {'status': status, 'headers': {'content-type': ct}, 'body': self.scrub(text)},
            })


def sse_capture(srv, rec, stop, out):
    req = urllib.request.Request(srv.base + '/api/event', headers=srv.headers)
    buf = []
    try:
        with urllib.request.urlopen(req, timeout=5) as r:
            while not stop.is_set():
                try:
                    line = r.readline()
                except socket.timeout:
                    continue
                if not line:
                    break
                buf.append(line.decode('utf-8', 'replace'))
    except Exception as e:
        if not stop.is_set():
            print('  sse ended:', e)
    out.append(rec.scrub(''.join(buf)))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('spec')
    ap.add_argument('outdir')
    ap.add_argument('--name', default='server-v2')
    ap.add_argument('--opencode', default='opencode')
    args = ap.parse_args()
    spec = json.load(open(args.spec))
    version = subprocess.run([args.opencode, '--version'], capture_output=True, text=True).stdout.strip()
    srv = Server(args.opencode)
    rec = Recorder(srv)
    stop, sse_out = threading.Event(), []
    t = threading.Thread(target=sse_capture, args=(srv, rec, stop, sse_out), daemon=True)
    t.start()
    try:
        time.sleep(1)
        for path, items in spec['paths'].items():
            op = items.get('get')
            if not op or '{' in path or op.get('operationId') in SKIP:
                continue
            if any(p.get('required') for p in op.get('parameters', [])):
                continue
            rec.call('GET', path)
        # scenario: session + pty life cycle (no model calls)
        st, s = rec.call('POST', '/api/session', {'title': 'fixture session'})
        sid = (s.get('data') or {}).get('id') if isinstance(s, dict) else None
        if sid:
            for sub in ('', '/context', '/message', '/permission', '/form', '/inbox', '/diff'):
                rec.call('GET', f'/api/session/{sid}{sub}')
        st, p = rec.call('POST', '/api/pty', {'command': '/bin/sh', 'args': ['-c', 'echo fixture; sleep 2'], 'title': 'fixture'})
        pid = (p.get('data') or {}).get('id') if isinstance(p, dict) else None
        if pid:
            rec.call('GET', f'/api/pty/{pid}')
            time.sleep(2.5)
            rec.call('DELETE', f'/api/pty/{pid}')
        rec.call('GET', '/api/session/ses_doesnotexist')
        if sid:
            rec.call('DELETE', f'/api/session/{sid}')
        rec.call('GET', '/api/session')
        time.sleep(1)
    finally:
        stop.set()
        t.join(5)
        srv.stop()
    if sse_out and sse_out[0]:
        rec.add('GET', '/api/event', None, 200, 'text/event-stream', sse_out[0])
    os.makedirs(args.outdir, exist_ok=True)
    cassette = {'version': 1,
                'metadata': {'name': args.name, 'tags': ['ocore-c', 'replay'], 'model': version,
                             'recordedAt': time.strftime('%Y-%m-%dT%H:%M:%SZ', time.gmtime())},
                'interactions': rec.items}
    out = os.path.join(args.outdir, args.name + '.json')
    with open(out, 'w') as f:
        json.dump(cassette, f, indent=1, ensure_ascii=False)
        f.write('\n')
    print(f'wrote {out}: {len(rec.items)} interactions')


if __name__ == '__main__':
    main()
