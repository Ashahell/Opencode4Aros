#!/usr/bin/env python3
"""h2seq_test.py H2SEQ - h2seq against a stand-in OpenCode server, no model.

The server plays the agent. In one k=1 run: a proposal with an off-surface file is retried and must
start from its allowed edits; a proposer whose session ends in an error gives no reply although it
wrote one, and shows as an execution failure; a rollout that runs out of time says so in its
trajectory; no rollout can read another's workspace while it runs. Then reruns: the same inputs
reuse the rollouts, a changed task does not. Last, h2isolate.sh in a real sandbox empties the
shared temporary directories and nothing else."""
import http.server, json, os, pathlib, shutil, subprocess, sys, tempfile, threading, urllib.parse

ROOT = pathlib.Path(__file__).resolve().parents[2]
H2SEQ = str(pathlib.Path(sys.argv[1]).resolve())
(ROOT / "build").mkdir(exist_ok=True)
S = pathlib.Path(tempfile.mkdtemp(prefix="h2sq.", dir=ROOT / "build"))     # not /tmp: the sandbox replaces it
sessions, seen, fails = {}, {}, 0


def check(what, ok, got=""):
    global fails
    print("PASS" if ok else "FAIL", what, "" if ok else got)
    fails += not ok


def say(text):
    return {"type": "assistant", "content": [{"type": "text", "text": text}]}


def agent(s):
    """What the 'agent' does on the prompt: files in its workspace, then its messages."""
    ws, title = pathlib.Path(s["dir"]), s["title"]
    done = {"type": "idle", "outcome": "succeeded"}
    if "/proposer/" in s["dir"]:
        prompt = ws / "context/harness/systemprompt.md"
        seen.setdefault(title, []).append(prompt.read_text())
        (ws / "output").mkdir(exist_ok=True)
        (ws / "output/answer.md").write_text("<notes>notes of %s</notes>" % title)
        if title == "inv1.a1":
            prompt.write_text(prompt.read_text() + "\nRule from inv1.\n")
            (ws / "context/harness/Off Surface.txt").write_text("no\n")
        if title.startswith("dom1"):
            prompt.write_text(prompt.read_text() + "\nHalf made.\n")
            return [say("half made"), {"type": "idle", "outcome": "failed", "error": {"message": "quota used up"}}]
        return [say("ok"), done]
    others = [d for d in ws.parent.iterdir() if d != ws] + list((ws.parent.parent / "proposer").glob("*"))
    seen.setdefault("open", []).extend(str(d) for d in others if os.access(d, os.R_OK))
    seen.setdefault("others", []).append(len(others))
    seen.setdefault("rollouts", []).append(title)
    (ws / "answer.md").write_text("answer\n")
    if title.endswith("/inv1"):
        return [say("still working")]
    return [say("done"), done]


class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass

    def reply(self, obj, status=200, raw=None):
        b = raw if raw is not None else json.dumps(obj).encode()
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(b)))
        self.end_headers()
        self.wfile.write(b)

    def parts(self):
        u = urllib.parse.urlsplit(self.path)
        q = {k: v[0] for k, v in urllib.parse.parse_qs(u.query).items()}
        return urllib.parse.unquote(u.path), q, q.get("location[directory]", "")

    def do_POST(self):
        path, q, _ = self.parts()
        body = self.rfile.read(int(self.headers.get("Content-Length") or 0))
        if path == "/api/experimental/fs/write":
            p = pathlib.Path(q["path"])
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_bytes(body)
            return self.reply({})
        j = json.loads(body)
        if path == "/api/session":
            sid = "s%d" % len(sessions)
            sessions[sid] = {"dir": j["location"]["directory"], "title": j["title"], "messages": []}
            return self.reply({"id": sid})
        s = sessions[path.split("/")[3]]
        if path.endswith("/shell"):
            r = subprocess.run(["sh", "-c", j["command"]], cwd=s["dir"], capture_output=True, text=True)
            s["messages"] = [{"type": "shell", "status": "completed", "exit": r.returncode, "output": {"output": r.stdout + r.stderr}}]
        else:
            s["messages"] = [{"type": "user", "text": j["text"]}] + agent(s)
        self.reply({})

    def do_GET(self):
        path, q, loc = self.parts()
        if path == "/api/location":
            return self.reply({"project": {"directory": loc}})
        if path == "/api/experimental/job":
            return self.reply({"data": []})
        if path.startswith("/api/fs/read/"):
            f = pathlib.Path(loc) / path[len("/api/fs/read/"):]
            return self.reply(None, raw=f.read_bytes()) if f.is_file() else self.reply({}, 404)
        if path == "/api/fs/list":
            d = pathlib.Path(loc) / q["path"]
            return self.reply({"data": [{"path": str(e.relative_to(loc)), "type": "directory" if e.is_dir() else "file"}
                                        for e in sorted(d.iterdir())]})
        if path.endswith("/message"):
            ms = sessions[path.split("/")[3]]["messages"]
            ms = ms[::-1] if q.get("order") == "desc" else ms
            return self.reply({"data": ms[:int(q.get("limit", 200))], "cursor": {}})
        self.reply({}, 404)


def run(prompt, *more):
    bench = {"name": "t", "prompts": {"work": "write one file"}, "leak_globs": [],
             "tasks": [{"id": "t1", "prompt": prompt, "source": {"in.txt": "x\n"}, "deliverable": "answer.md",
                        "checks": [{"name": "there", "cmd": "test -s answer.md"}]}]}
    (S / "bench.json").write_text(json.dumps(bench))
    seen.clear()
    r = subprocess.run([H2SEQ, "http://127.0.0.1:%d" % srv.server_port, "pw", str(S / "bench.json"), str(S / "tree"), str(S / "work"),
                        str(S / "out"), "k=1", "secs=2", "audit=%s" % (S / "audit"), "isolate=%s" % (ROOT / "tools/h2/h2isolate.sh"), *more],
                       capture_output=True, text=True, timeout=300)
    return r, json.loads((S / "out/t1/mode.json").read_text())


srv = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
threading.Thread(target=srv.serve_forever, daemon=True).start()
try:
    (S / "tree").mkdir()
    (S / "tree/systemprompt.md").write_text("Base rules.\n")
    r, mode = run("Do the task.")
    st = {x["label"]: x for x in mode["stages"]}
    log = r.stdout[-1500:] + r.stderr[-1500:]
    check("the off-surface proposal is retried", len(seen.get("inv1.a2", [])) == 1, log)
    check("the retry starts from its allowed edits", "Rule from inv1." in (seen.get("inv1.a2") or [""])[0], seen.get("inv1.a2"))
    check("the retried edits are adopted", not st["inv1"]["fell_back"] and not st["inv1"]["execution_failed"], st["inv1"])
    check("a session that ended in an error is no proposal", st["dom1"]["fell_back"] and "quota used up" in st["dom1"]["error"], st["dom1"])
    check("it is an execution failure", st["dom1"]["execution_failed"] and not mode["ok"]
          and any(e.startswith("seq: dom1: proposer execution failed: ") for e in mode["errors"]), mode["errors"])
    check("the finals are still selected and judged", r.returncode == 0 and "chose c1" in r.stdout, log)
    runs = {p.name.split("__")[-1]: json.loads(p.read_text()) for p in (S / "out/runs").glob("*.json")}
    check("a run that timed out says so in its trajectory", runs["inv1.json"]["trajectory"].endswith("still running")
          and "[ERROR] timed out after 2s" in runs["inv1.json"]["trajectory"], runs["inv1.json"]["trajectory"])
    check("a clean run has no such line", "[ERROR]" not in runs["base1.json"]["trajectory"], runs["base1.json"]["trajectory"])
    check("other workspaces are closed during a rollout", max(seen["others"]) >= 4 and not seen["open"], (seen["others"], seen["open"]))
    check("and open again afterwards", all(os.access(d, os.R_OK | os.X_OK) for d in (S / "work").glob("*/*")))

    r, mode = run("Do the task.")
    check("the same inputs reuse every rollout", not seen.get("rollouts"), seen.get("rollouts"))
    r, mode = run("Do another task.")
    check("a changed task runs again", len(seen.get("rollouts", [])) == 4, seen.get("rollouts"))
    for p in (S / "out/runs").glob("*.json"):
        d = json.loads(p.read_text())
        d.pop("inputs")
        p.write_text(json.dumps(d))
    r, mode = run("Do another task.")
    check("records without a digest are still reused", not seen.get("rollouts"), seen.get("rollouts"))

    # the temporary directories, in a sandbox like h2sandbox.sh's
    iso = S / "iso"
    for d in ("work/runs/a", "work/runs/b", "tmp/opencode/x"): (iso / d).mkdir(parents=True)
    (iso / "tmp/.keep.so").write_text("server\n")
    (iso / "tmp/left.c").write_text("solution\n")
    script = ("mkdir -p /tmp/bound /tmp/opencode-pty-1; echo s > /tmp/left.c; sh %s lock %s; echo rc=$?; ls -A /tmp %s/tmp %s/tmp/opencode; "
              "ls %s/work/runs/b" % (ROOT / "tools/h2/h2isolate.sh", iso / "work/runs/a", iso, iso, iso))
    r = subprocess.run(["bwrap", "--ro-bind", "/", "/", "--dev", "/dev", "--proc", "/proc", "--tmpfs", "/tmp", "--bind", str(iso), str(iso),
                        "--bind", str(iso / "work/runs/a"), "/tmp/mounted/ws", "--unshare-pid", "--die-with-parent",
                        "--setenv", "TMPDIR", str(iso / "tmp"), "sh", "-c", script], capture_output=True, text=True)
    out = r.stdout
    check("in the sandbox the shared temporary files go", "rc=0" in out and "left.c" not in out and "\nx\n" not in out, out + r.stderr)
    check("mounts and the server's own files stay", "mounted" in out and "opencode-pty-1" in out and "bound" not in out and ".keep.so" in out and (iso / "work/runs/a").is_dir(), out)
    check("another workspace cannot be listed", "Permission denied" in r.stderr, r.stderr)
    (S / "mark").write_text("x")
    r = subprocess.run(["sh", str(ROOT / "tools/h2/h2isolate.sh"), "lock", str(iso / "work/runs/a")],
                       env={"PATH": os.environ["PATH"], "TMPDIR": str(S)}, capture_output=True, text=True)
    check("outside a sandbox no temporary file is touched", r.returncode == 0 and (S / "mark").exists(), r.stderr)
    r = subprocess.run(["sh", str(ROOT / "tools/h2/h2isolate.sh"), "lock", "/etc"], capture_output=True, text=True)
    check("a path that is no workspace is refused", r.returncode == 2, r.returncode)
finally:
    srv.shutdown()
    for d in S.glob("**/runs/*"):
        if d.is_dir(): d.chmod(0o700)
    shutil.rmtree(S, ignore_errors=True)
print("h2seq_test:", "%d failure(s)" % fails if fails else "all pass")
sys.exit(1 if fails else 0)
