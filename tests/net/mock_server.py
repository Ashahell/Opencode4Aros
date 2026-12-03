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
  GET  /api/stats         {"streams": n, "ws_close": [close codes clients sent]}
  GET  /api/ws            WebSocket (Basic auth, or ?ticket=t-1). Echoes each message with its
                          opcode, except the text commands:
                            big:N    a binary message of N bytes (i % 251) in three frames
                            ping     a ping; "pong-ok" once the client's pong arrives
                            flood:N  N text messages "m0".."m<N-1>"
                            close    a close frame (1000), then waits for the client's
                            drop     closes the TCP stream without a close frame
"""
import base64, hashlib, json, socket, struct, sys, threading, time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlparse, parse_qs

GOOD = {"opencode:pw", "opencode:tok-1"}
STATE = {"streams": 0, "ws_close": []}
WS_GUID = b"258EAFA5-E914-47DA-95CA-C5AB0DC85B11"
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
        if u.path == "/api/ws" and parse_qs(u.query).get("ticket") == ["t-1"]:
            return self.ws()
        if not self.authed():
            return self.send_json(401, {"error": "unauthorized"})
        if u.path == "/api/ws":
            return self.ws()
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

    # ---- WebSocket (RFC 6455, server side, enough for the tests)
    def ws(self):
        key = self.headers.get("sec-websocket-key", "").encode()
        self.send_response(101)
        self.send_header("upgrade", "websocket")
        self.send_header("connection", "Upgrade")
        self.send_header("sec-websocket-accept", base64.b64encode(hashlib.sha1(key + WS_GUID).digest()).decode())
        self.end_headers()
        self.wfile.flush()
        self.close_connection = True
        try:
            self.ws_loop()
        except (BrokenPipeError, ConnectionResetError, EOFError):
            pass

    def ws_send(self, op, data, fin=True):
        n = len(data)
        h = bytes([(0x80 if fin else 0) | op])
        if n < 126:
            h += bytes([n])
        elif n < 65536:
            h += bytes([126]) + struct.pack(">H", n)
        else:
            h += bytes([127]) + struct.pack(">Q", n)
        self.wfile.write(h + data)
        self.wfile.flush()

    def ws_read(self):
        def get(n):
            b = self.rfile.read(n)
            if len(b) < n:
                raise EOFError
            return b
        b0, b1 = get(2)
        n = b1 & 0x7F
        if n == 126:
            n = struct.unpack(">H", get(2))[0]
        elif n == 127:
            n = struct.unpack(">Q", get(8))[0]
        mask = get(4) if b1 & 0x80 else b"\0\0\0\0"
        data = bytes(c ^ mask[i % 4] for i, c in enumerate(get(n)))
        return b0 & 0x80, b0 & 0x0F, data

    def ws_message(self):
        """(opcode, data) of the next data message or close; answers nothing itself."""
        op0, parts = None, []
        while True:
            fin, op, data = self.ws_read()
            if op in (8, 9, 10):
                return op, data
            if op0 is None:
                op0 = op
            parts.append(data)
            if fin:
                return op0, b"".join(parts)

    def ws_loop(self):
        while True:
            op, data = self.ws_message()
            if op == 8:
                with LOCK:
                    STATE["ws_close"].append(struct.unpack(">H", data[:2])[0] if len(data) >= 2 else 0)
                self.ws_send(8, data[:2])
                return
            if op in (9, 10):
                continue
            text = data.decode(errors="replace") if op == 1 else ""
            if text.startswith("big:"):
                n = int(text[4:])
                blob = bytes(i % 251 for i in range(n))
                a, b = n // 3, 2 * n // 3
                self.ws_send(2, blob[:a], fin=False)
                self.ws_send(0, blob[a:b], fin=False)
                self.ws_send(0, blob[b:], fin=True)
            elif text == "ping":
                self.ws_send(9, b"pp")
                while True:
                    op2, d2 = self.ws_message()
                    if op2 == 10 and d2 == b"pp":
                        break
                self.ws_send(1, b"pong-ok")
            elif text.startswith("flood:"):
                for i in range(int(text[6:])):
                    self.ws_send(1, b"m%d" % i)
            elif text == "close":
                self.ws_send(8, struct.pack(">H", 1000))
                try:
                    while self.ws_message()[0] != 8:
                        pass
                except EOFError:
                    pass
                return
            elif text == "drop":
                self.connection.shutdown(socket.SHUT_RDWR)
                return
            else:
                self.ws_send(op, data)


def main():
    srv = ThreadingHTTPServer(("127.0.0.1", 0), H)
    srv.daemon_threads = True
    with open(sys.argv[1], "w") as f:
        f.write(str(srv.server_address[1]))
    srv.serve_forever()


if __name__ == "__main__":
    main()
