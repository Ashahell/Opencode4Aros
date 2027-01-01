#!/usr/bin/env python3
"""storecases.py - scenarios for storerun.c and storerun.blood, and the comparison of what they print.
  storecases.py make OUT [SEED [RANDOM]]   the fixture cases, the fuzz corpus and RANDOM (400) random sessions
  storecases.py diff SCENARIOS C_OUT BLOOD_OUT"""
import copy, json, pathlib, random, re, sys
T = pathlib.Path(__file__).resolve().parent.parent / "tests"
line = lambda o: json.dumps(o, separators=(",", ":"), ensure_ascii=False) + "\n"
SYNC = ["session", "messages", "pending", "permissions", "forms", "globalforms", "location", "catalog"]
LOADED = [{"id": "evt_connected", "type": "server.connected", "data": {}}, {"run": 1}] + \
    [{"sync": w, "id": "ses_a"} for w in ("session", "messages", "permissions", "forms", "pending")] + [{"sync": "location"}, {"run": 1}]

def loads(t):
    try: return json.loads(t)
    except ValueError: return None

def spoil(r, o):
    """One random place of an event or an answer changed: a member gone, renamed or of another type."""
    o = copy.deepcopy(o); at = o
    while True:
        ks = [k for k in (at if isinstance(at, dict) else range(len(at))) if isinstance(at[k], (dict, list)) and at[k]]
        if not ks or r.random() < .35: break
        at = at[r.choice(ks)]
    if at:
        k = r.choice(list(at)) if isinstance(at, dict) else r.randrange(len(at))
        if r.random() < .4: del at[k]
        else: at[k] = r.choice([None, 0, -3, 1.5, True, False, "", "x", "ses_a", "msg_a1", "idle", "é", [], {}, {"id": "q"}, [1, "a"]])
    return o

def grow(r, o, names):
    """One member more, somewhere in an event's data: what the store reads and the fixture's event leaves out."""
    o = copy.deepcopy(o); at = o
    while True:
        ks = [k for k in at if isinstance(at[k], dict)]
        if not ks or (at is not o and r.random() < .7): break
        at = at[r.choice(ks)]
    at[r.choice(names)] = r.choice([{"k": r.randrange(9)}, {"k": "v", "id": "i"}, "text", "shutdown", "global", True, 7, [{"id": "q"}]])
    return o

def strings(o, k, out):
    if isinstance(o, dict):
        for a, b in o.items(): strings(b, a, out)
    elif isinstance(o, list):
        for b in o: strings(b, k, out)
    elif isinstance(o, str) and k and k.lower().endswith("id"): out.setdefault(k, set()).add(o)

def reid(r, o, pool):
    """Ids swapped for others of the same member name, so that events meet each other's messages and parts."""
    if isinstance(o, dict): return {k: r.choice(pool[k]) if isinstance(v, str) and k in pool and r.random() < .25 else reid(r, v, pool) for k, v in o.items()}
    return [reid(r, v, pool) for v in o] if isinstance(o, list) else o

def make(out, seed=1, count=400):
    r = random.Random(seed); fx = json.load(open(T / "fixtures/store/folds-2.7.0.json")); f = open(out, "w", encoding="utf-8", newline="\n")
    start = [{"new": "/project", "quiet": 1}, {"routes": fx["routes"], "quiet": 1}]
    for c in fx["cases"]:
        for o in start + (LOADED if c["state"] == "loaded" else []) + [c["event"], {"run": 1}]: f.write(line(o))
    for p in sorted((T / "fuzz/corpus/store").iterdir()):
        f.write(line({"new": "/w", "quiet": 1}))
        for l in p.read_bytes().split(b"\n"):
            try: o = loads(l.decode("utf-8"))
            except UnicodeDecodeError: continue
            # An id the C cuts inside a character is no text for its JSON library, which then drops it: the stores cannot agree.
            sid = (o.get("data") or {}).get("sessionID") if isinstance(o, dict) and isinstance(o.get("data"), dict) else None
            if isinstance(sid, str) and len(sid.encode("utf-8", "replace")) > 95 and not sid.isascii(): continue
            if isinstance(o, dict) and "\\u0000" not in json.dumps(o): f.write(line(o))
    events = [c["event"] for c in fx["cases"]]
    session = [e for e in events if e["type"].startswith("session.")]
    turn = [e for e in session if e["type"].split(".")[1] in ("step", "text", "reasoning", "tool", "inbox", "execution", "compaction", "revert")]
    pool = {}; strings([events, fx["routes"]], "", pool); pool = {k: sorted(v) for k, v in pool.items()}
    answers = list(fx["routes"].values())
    store = (T.parent / "ocore/src/oc_store.c").read_text()
    names = sorted(set(re.findall(r'(?:jget|jstr)\([^"\n]*?"(\w+)"\)', store)) - {"sessionID", "type"})
    for n in range(count):
        for o in start + (LOADED if r.random() < .8 else []): f.write(line(o))
        for i in range(r.randrange(20, 120)):
            x = r.random()
            if x < .07: o = {"run": 1}
            elif x < .2:
                a = r.choice(answers); b = a.get("body")
                o = {"complete": r.choice([200, 200, 200, 404, 500, 0]), "body": spoil(r, b) if b and r.random() < .5 else b, "at": r.randrange(3)}
            elif x < .27: o = {"sync": r.choice(SYNC), "id": r.choice(["ses_a", "ses_a", "ses_b", "ses_new"]), "n": r.randrange(-1, 16)}
            else:
                o = reid(r, r.choice(turn if r.random() < .7 else events), pool); o["id"] = f"evt_{n}x{i}"; o["created"] = 1000 + i
                if r.random() < .12: o = spoil(r, o)
                if r.random() < .25: o = grow(r, o, names)
            if r.random() < .3: o = {**o, "quiet": 1}
            f.write(line(o))
    f.close()

def diff(cases, a, b):
    A, B = open(a, encoding="utf-8").read().splitlines(), open(b, encoding="utf-8").read().splitlines()
    told = [l for l in open(cases, encoding="utf-8").read().split("\n") if isinstance(loads(l), dict) and "quiet" not in loads(l)]
    bad = 0; pairs = lambda t: json.loads(t, object_pairs_hook=lambda p: p)   # the order of members counts
    for i, (x, y) in enumerate(zip(A, B)):
        if x == y or pairs(x) == pairs(y): continue
        bad += 1
        if bad <= 5:
            X, Y = loads(x) or {}, loads(y) or {}
            print(f"step {i + 1} differs, input: {told[i][:300]}")
            for k in X:
                if X[k] != Y.get(k): print(f"  {k}\n    C     {json.dumps(X[k])[:600]}\n    Blood {json.dumps(Y.get(k))[:600]}"); break
            else: print("  only the order of members differs")
    ok = not bad and len(A) == len(B) == len(told) and A
    print(f"{'PASS' if ok else 'FAIL'} store: {len(A)} steps in C, {len(B)} in Blood, {len(told)} expected, {bad} differ")
    return 0 if ok else 1

if __name__ == "__main__":
    a = sys.argv[1:]
    if a and a[0] == "make" and len(a) in (2, 3, 4): make(a[1], *map(int, a[2:]))
    elif a and a[0] == "diff" and len(a) == 4: sys.exit(diff(*a[1:]))
    else: sys.exit(__doc__)
