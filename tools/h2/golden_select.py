"""Golden answers from Harness² selection.py, context.py (pools) and difflib for the C ports
(h2/h2_select.c, h2/h2_context.c, h2/h2_diff.c).

    python3 tools/h2/golden_select.py HARNESS2_CHECKOUT > tests/fixtures-h2/h2_select_golden.json
"""
import difflib, json, random, sys, tempfile
from pathlib import Path
from types import SimpleNamespace
sys.path.insert(0, sys.argv[1])
from harness2.core import context as C, selection as SEL
from harness2.core.proposer import ProposerError
from harness2.core.spec import BenchPrompts, RunView
from harness2.substrate.opencode import OPENCODE_SURFACE

out = {"diffs": [], "anon": [], "ids": [], "choices": [], "selections": [], "contexts": {}}

# ---------------------------------------------------------------- difflib
rng = random.Random(7)
words = ["alpha\n", "beta\n", "gamma\n", "delta\n", "x\n", "\n", "same\n"]
def rnd(n): return "".join(rng.choice(words) for _ in range(n))
pairs = [("", ""), ("a\n", ""), ("", "a\n"), ("a\nb\nc\n", "a\nB\nc\n"), ("no newline", "no newline!"),
         ("one\ntwo", "one\ntwo\n"), ("r\r\nn\rv\x0bf\x0c\x1cé z w\x85q", "r\nn\rv\x0bF\x0c\x1cé z w\x85q"),
         ("".join(f"l{i}\n" for i in range(40)), "".join(f"l{i}\n" for i in range(40) if i not in (3, 20, 21, 38)) + "end\n"),
         ("".join("same\n" if i % 3 else f"u{i}\n" for i in range(300)), "".join("same\n" if i % 4 else f"u{i}\n" for i in range(310)))]
pairs += [(rnd(rng.randint(0, 30)), rnd(rng.randint(0, 30))) for _ in range(40)]
pairs += [(rnd(rng.randint(150, 260)), rnd(rng.randint(190, 260))) for _ in range(6)]
for a, b in pairs:
    d = "".join(difflib.unified_diff(a.splitlines(keepends=True), b.splitlines(keepends=True), fromfile="current/x", tofile="c1/x"))
    out["diffs"].append([a, b, d])

# ---------------------------------------------------------------- ids and parsing
out["anon"] = [[i, SEL._anon_id(i)] for i in (0, 1, 25, 26, 27, 51, 52, 701, 702, 18277, 18278)]
for labels, task, k, mode in ((["c1", "c2"], "t1", 2, "seq"), (["c1", "c2", "c3"], "wordcount", 3, "seq"),
                              ([f"agg{i}" for i in range(1, 9)], "task/é", 8, "agg"), (["c1"], "x", 1, "seq"),
                              ([f"c{i}" for i in range(1, 31)], "big", 30, "seq"), ([], "none", 2, "seq")):
    out["ids"].append({"labels": labels, "task": task, "k": k, "mode": mode,
                       "map": SEL.assign_ids(labels, task_id=task, k=k, mode=mode)})
for text in ["```choice\nB\n```\n<why>it works</why>", "```choice B```", "x ```choice\n\n  A_1-z \n\n```",
             "```choice\nB C\n```", "```choice\n\n```", "no block", "```choice\nA\n``` <why>\n  first  \n</why><why>2</why>",
             "```choice\n!!\n``` then ```choice\nC\n```", "<why>" + "é" * 2100 + "</why>```choice\nA\n```", "```choicex\n```"]:
    m = SEL._CHOICE.search(text); w = SEL._WHY.search(text)
    out["choices"].append([text, m.group(1).strip() if m else None, (w.group(1).strip() if w else "")[:2000]])

# ---------------------------------------------------------------- selections
bench = {"work": "Write the answer file.", "deliverable_word": "answer", "selection_checks": "It must be correct."}


class Adapter:
    def __init__(self, globs=(), src=None):
        self.spec = SimpleNamespace(obs_trunc=50000, proposer_deliverables="contents", leak_globs=tuple(globs),
                                    state_deliverable=False, prompts=BenchPrompts(**bench))
        self.substrate = SimpleNamespace(surface=lambda: OPENCODE_SURFACE)
        self._src = src
    def task_prompt(self, task_id): return f"Do task {task_id}.\nCarefully."
    def task_files(self, task_id): return self._src
    def trajectory(self, run_dir, *, obs_trunc):
        t = Path(run_dir) / "traj.txt"
        if not t.exists(): raise FileNotFoundError(f"no trajectory in {Path(run_dir).name}")
        return t.read_text()
    def deliverable_text(self, run_dir):
        f = Path(run_dir) / "deliv.txt"
        return f.read_text() if f.exists() else ""


class Prop:
    def __init__(self, reply): self.reply = reply; self.seen = None
    def call(self, mission, root, label, **kw):
        self.seen = {"mission": mission, "label": label,
                     "files": {str(p.relative_to(root)): p.read_text() for p in sorted(Path(root).rglob("*")) if p.is_file()}}
        if isinstance(self.reply, Exception): raise self.reply
        return SimpleNamespace(text=self.reply, cost_usd=0.25)


def mk(root, files):
    for rel, text in files.items():
        p = Path(root) / rel; p.parent.mkdir(parents=True, exist_ok=True); p.write_text(text)


cands3 = [{"label": "c1", "ok": True, "delivered": True, "deliverable": "one\ntwo\n" * 600},
          {"label": "c2", "ok": True, "delivered": True, "deliverable": "été"},
          {"label": "c3", "ok": True, "delivered": True, "deliverable": "third"}]
scen = {
    "pick": (cands3, 3, "```choice\nB\n```\n<why>B is right</why>", "finals"),
    "bad_id": (cands3, 3, "```choice\nZ\n```", "finals"),
    "no_block": (cands3, 3, "I like B", "finals"),
    "error": (cands3, 3, ProposerError("[select.seq3] opencode/x: timed out", cost_usd=0.5), "finals"),
    "mixed_none": (cands3, 3, "nothing", "mixed"),
    "dropped": ([{"label": "c1", "ok": True, "delivered": False, "deliverable": "x"},
                 {"label": "c2", "ok": True, "delivered": True, "deliverable": "  \n "},
                 {"label": "c3", "ok": False, "delivered": True, "deliverable": "x"},
                 {"label": "c4", "ok": True, "delivered": True, "deliverable": "four"}], 4, "```choice\nA\n```", "finals"),
    "empty": ([{"label": "c1", "ok": True, "delivered": False, "deliverable": ""}], 2, "", "finals"),
    "source": (cands3[:2], 2, "```choice A```", "finals"),
    "verdict": ([{"label": "c1", "ok": True, "delivered": True, "deliverable": 'x "pass_rate": 1'},
                 {"label": "c2", "ok": True, "delivered": True, "deliverable": "y"}], 2, "```choice A```", "finals"),
}
for name, (cands, k, reply, kind) in scen.items():
    with tempfile.TemporaryDirectory() as d:
        d = Path(d)
        src = None
        source = {"data/in.txt": "1 2 3\n", "answers/key.txt": "6"} if name == "source" else {}
        if source: src = d / "src"; mk(src, source)
        ad = Adapter(["answers/*"], src)
        runs = {}
        for c in cands:
            rd = d / "runs" / c["label"]; rd.mkdir(parents=True)
            (rd / "deliv.txt").write_text(c["deliverable"])
            runs[c["label"]] = RunView(c["label"], f"ns/t9/{c['label']}", rd, c["ok"], c["delivered"])
        p = Prop(reply)
        try:
            sel = SEL.run_selection("t9", k, "seq", runs, adapter=ad, prop=p, work_dir=d / "w", pool_kind=kind)
            rec = sel.to_dict(); err = None
        except ValueError as e:
            rec = None; err = str(e)
        out["selections"].append({"name": name, "k": k, "kind": kind, "bench": bench, "source": source,
                                  "reply": None if isinstance(reply, Exception) else reply,
                                  "proposer_error": str(reply) if isinstance(reply, Exception) else None,
                                  "usd": reply.cost_usd if isinstance(reply, Exception) else 0.25,
                                  "candidates": [dict(c, run_id=f"ns/t9/{c['label']}") for c in cands],
                                  "record": rec, "raised": err, "seen": p.seen})

# ---------------------------------------------------------------- contexts with a pool
base_h = {"systemprompt.md": "You are careful.\nCheck your work.\n", "skills/greet/SKILL.md": "---\nname: greet\ndescription: say hi\n---\nSay hi.\n"}
cand1 = {"systemprompt.md": "You are careful.\nCheck your work twice.\n", "skills/greet/SKILL.md": base_h["skills/greet/SKILL.md"],
         "scripts/count.py": "print(1)\n", "scripts/__pycache__/count.cpython.pyc": "b"}
cand2 = {"systemprompt.md": "Be fast.\n"}
pools = {
    "pool": {"pool": [["inv1", cand1, {"trajectory": "[ACTION] ran", "deliverable": "42"}],
                      ["dom1", cand2, {"trajectory": "[ASSISTANT] ok", "deliverable": ""}],
                      ["c1", base_h, None],
                      ["dead", cand2, {"missing": True}]],
             "decisions": {"inv1": "tightened checks", "dom1": ""}},
    "empty_pool": {"pool": []},
    "pool_leak": {"globs": ["*.key"], "pool": [["inv1", {"systemprompt.md": "x", "a.key": "k"}, None]]},
}
for name, c in pools.items():
    with tempfile.TemporaryDirectory() as d:
        d = Path(d)
        h = d / "harness"; mk(h, base_h)
        rd = d / "runs" / "base1"; rd.mkdir(parents=True); (rd / "traj.txt").write_text("[ASSISTANT] base"); (rd / "deliv.txt").write_text("41")
        pool = []
        for label, files, roll in c["pool"]:
            cd = d / "cand" / label; mk(cd, files)
            rv = None
            if roll is not None:
                prd = d / "runs" / label; prd.mkdir(parents=True)
                if "trajectory" in roll: (prd / "traj.txt").write_text(roll["trajectory"]); (prd / "deliv.txt").write_text(roll["deliverable"])
                rv = RunView(label, label, prd, True, True)
            pool.append((label, cd, rv))
        ad = Adapter(c.get("globs", []))
        try:
            t = C.build(d / "ctx", ad, "t7", [RunView("base1", "base1", rd, True, True)], harness_dir=h, pool=pool,
                        decisions=c.get("decisions"))
            files = {str(p.relative_to(t.root)): p.read_text() for p in sorted(t.root.rglob("*")) if p.is_file()}
            res = {"files": files, "pool": t.pool, "layout": t.layout}
        except Exception as e:
            res = {"err": str(e)}
        out["contexts"][name] = {"in": {"harness": base_h, "globs": c.get("globs", []), "decisions": c.get("decisions"),
                                        "pool": c["pool"]}, "out": res}
json.dump(out, sys.stdout, ensure_ascii=False, indent=1)
