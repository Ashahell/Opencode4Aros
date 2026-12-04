#!/usr/bin/env python3
"""machine_drive.py BASE MACHINE HOME MODEL [SECS] [TEXT] - a model works on a paired machine's files.

Creates a session on BASE (password "pw"), asks MODEL (provider/model) to read MACHINE:HOME/hello.txt and
to write MACHINE:HOME/sub/new.txt, approves every permission request once, and waits until the run ends.
Prints the tools the model called and the reply; the caller checks the worker's disk. TEXT replaces the
prompt; "{m}" and "{h}" in it become MACHINE and HOME.
"""
import base64
import json
import sys
import time
import urllib.request

base, machine, home, model = sys.argv[1:5]
secs = int(sys.argv[5]) if len(sys.argv) > 5 else 180
auth = "Basic " + base64.b64encode(b"opencode:pw").decode()


def call(method, path, body=None):
    data = json.dumps(body).encode() if body is not None else None
    req = urllib.request.Request(base + path, data=data, method=method,
                                 headers={"authorization": auth, "content-type": "application/json"})
    try:
        with urllib.request.urlopen(req, timeout=30) as r:
            raw = r.read()
            return r.status, json.loads(raw) if raw else None
    except urllib.error.HTTPError as e:
        return e.code, e.read().decode(errors="replace")[:300]


provider, mid = model.split("/", 1)
st, s = call("POST", "/api/session", {"title": "machine drive", "model": {"providerID": provider, "id": mid}})
sid = (s.get("data") or s)["id"]
print("session", sid)
text = (f"Use your tools only. 1) Read the file {machine}:{home}/hello.txt. "
        f"2) Write a new file {machine}:{home}/sub/new.txt whose whole content is exactly: written by the model "
        f"3) Then reply with the first line of hello.txt and nothing else.")
if len(sys.argv) > 6:
    text = sys.argv[6].replace("{m}", machine).replace("{h}", home)
st, _ = call("POST", f"/api/session/{sid}/prompt", {"text": text})
print("prompt", st)
end, approved = time.time() + secs, 0
while time.time() < end:
    time.sleep(2)
    st, perms = call("GET", f"/api/session/{sid}/permission")
    for p in (perms or {}).get("data", []) if isinstance(perms, dict) else (perms or []):
        rid = p.get("id")
        if rid:
            call("POST", f"/api/session/{sid}/permission/{rid}/reply", {"decision": "always"})
            approved += 1
            print("approved", p.get("action") or p.get("permission") or "", json.dumps(p)[:160])
    st, msgs = call("GET", f"/api/session/{sid}/message")
    items = (msgs or {}).get("data", []) if isinstance(msgs, dict) else []
    if items and items[0].get("type") == "idle":
        break
st, msgs = call("GET", f"/api/session/{sid}/message")
items = list(reversed((msgs or {}).get("data", []))) if isinstance(msgs, dict) else []
tools, reply = [], ""
for m in items:
    for c in m.get("content", []) or []:
        if c.get("type") == "tool":
            tools.append(f'{c.get("name") or c.get("tool")}:{(c.get("state") or {}).get("status", "")}')
        elif c.get("type") == "text" and m.get("type") == "assistant":
            reply = c.get("text", "")
print("approved", approved)
print("tools", " ".join(tools))
print("reply", reply.strip()[:200])
print("outcome", items[-1].get("outcome") if items else "none")
