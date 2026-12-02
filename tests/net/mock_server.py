"""mock_server.py - a small stand-in for `opencode serve` for the oc_net tests.

  python3 -I tests/net/mock_server.py PORTFILE

Binds 127.0.0.1:0, writes the port to PORTFILE, serves until killed. Password "pw" (user
"opencode"), or the pairing token "tok-1" after /auth/connect/CODE-1.
  GET  /api/echo?x=..     {"x": ..., "method": ...}
  POST /api/echo          echoes the JSON body
  POST /api/drop          reads the body, then closes without answering (request delivered)
  GET  /api/slow          answers after 3 s
  GET  /api/event         server.connected, 4 text deltas, a comment; then closes after
                          STREAM_LIFE s (first stream) or stays open with heartbeats
  GET  /auth/connect/C    {"token": "tok-1"} for CODE-1, 404 otherwise
  GET  /api/stats         {"streams": n}
"""
import base64, json, socket, sys, threading, time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlparse, parse_qs

GOOD = {"opencode:pw", "opencode:tok-1"}
STATE = {"streams": 0}
LOCK = threading.Lock()


class H(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *a):
        pass

    def authed(self):
        h = self.headers.get("authorization", "")
        if not h.startswith("Basic "):
            return False
        try:
            return base64.b64decode(h[6:]).decode() in GOOD
        except Exception:
            return False

    def send_json(self, code, obj):
        b = json.dumps(obj).encode()
        self.send_response(code)
        self.send_header("content-type", "application/json")
        self.send_header("content-length", str(len(b)))
        self.end_headers()
        self.wfile.write(b)

    def body(self):
        n = int(self.headers.get("content-length", "0") or 0)
        return self.rfile.read(n) if n else b""

    def do_GET(self):
        u = urlparse(self.path)
        if u.path.startswith("/auth/connect/"):
            code = u.path.rsplit("/", 1)[1]
            return self.send_json(200, {"token": "tok-1"}) if code == "CODE-1" else self.send_json(404, {"error": "unknown"})
        if not self.authed():
            return self.send_json(401, {"error": "unauthorized"})
        if u.path == "/api/echo":
            q = {k: v[0] for k, v in parse_qs(u.query).items()}
            return self.send_json(200, {"x": q.get("x"), "method": "GET"})
        if u.path == "/api/slow":
            time.sleep(3)
            return self.send_json(200, {"slow": True})
        if u.path == "/api/stats":
            with LOCK:
                return self.send_json(200, dict(STATE))
        if u.path == "/api/event":
            return self.stream()
        return self.send_json(404, {"error": "no route"})

    def do_POST(self):
        u = urlparse(self.path)
        if not self.authed():
            self.body()
            return self.send_json(401, {"error": "unauthorized"})
        b = self.body()
        if u.path == "/api/echo":
            return self.send_json(200, {"body": json.loads(b or b"null"), "method": "POST"})
        if u.path == "/api/drop":
            self.close_connection = True
            self.connection.shutdown(socket.SHUT_RDWR)
            return
        return self.send_json(404, {"error": "no route"})

    def stream(self):
        with LOCK:
            STATE["streams"] += 1
            n = STATE["streams"]
        self.send_response(200)
        self.send_header("content-type", "text/event-stream")
        self.send_header("cache-control", "no-cache")
        self.end_headers()
        self.close_connection = True

        def ev(o):
            self.wfile.write(b"data: " + json.dumps(o).encode() + b"\n\n")
            self.wfile.flush()

        try:
            ev({"type": "server.connected", "data": {"n": n}})
            for i, d in enumerate(["he", "ll", "o ", "world"]):
                ev({"type": "session.text.delta", "data": {"sessionID": "s", "assistantMessageID": "m", "ordinal": 0, "delta": d}})
            self.wfile.write(b": heartbeat\n\n")
            self.wfile.flush()
            if n == 1:
                time.sleep(0.5)
                return  # the first stream ends: the client must reconnect
            while True:
                time.sleep(0.5)
                self.wfile.write(b": heartbeat\n\n")
                self.wfile.flush()
        except (BrokenPipeError, ConnectionResetError):
            pass


def main():
    srv = ThreadingHTTPServer(("127.0.0.1", 0), H)
    srv.daemon_threads = True
    with open(sys.argv[1], "w") as f:
        f.write(str(srv.server_address[1]))
    srv.serve_forever()


if __name__ == "__main__":
    main()
