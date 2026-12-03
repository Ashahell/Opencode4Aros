"""Golden answers from Harness² ledger.py and context.py for the C ports (h2/h2_ledger.c,
h2/h2_context.c).

    python3 tools/h2/golden_core.py HARNESS2_CHECKOUT > tests/fixtures-h2/h2_core_golden.json
"""
import fnmatch, json, sys, tempfile
from pathlib import Path
from types import SimpleNamespace
sys.path.insert(0, sys.argv[1])
from harness2.core import context as C
from harness2.core.ledger import Ledger, BudgetError
from harness2.core.spec import RunView

out = {"ledger": [], "fnmatch": [], "contexts": {}, "tree_verdicts": {}}

# ledger: scenarios as op lists
scen = {
    "exact1": (1, [["r", "base1", 0.25], ["r", "inv1", 0.1], ["r", "dom1", 0.3333333], ["r", "fin1", 0],
                   ["s", "inv1", 1.1, 1], ["s", "dom1", 0.2, 2], ["s", "agg1", 0.0000004, 1]]),
    "short2": (2, [["r", "base1", 0.5], ["s", "inv1", 0.0, 3]]),
    "dupes": (1, [["r", "a", 0], ["r", "a", 0], ["r", "b", 0], ["r", "c", 0], ["s", "x", 0, 1], ["s", "y", 0, 1], ["s", "x", 0, 1]]),
    "empty": (3, []),
}
for name, (k, ops) in scen.items():
    l = Ledger("seq", "task-7", k)
    for op in ops:
        if op[0] == "r": l.rollout(op[1], op[2])
        else: l.session(op[1], op[2], attempts=op[3])
    try: l.assert_identity(); err = None
    except BudgetError as e: err = str(e)
    out["ledger"].append({"name": name, "k": k, "ops": ops, "err": err, "dict": l.to_dict()})

for n, p in [("a/b.txt", "*.txt"), ("a/b.txt", "a/*"), ("answers/key.json", "answers/*"), ("x/answers/key.json", "*/answers/*"),
             ("k1", "k?"), ("k12", "k?"), ("kb", "k[abc]"), ("kd", "k[!abc]"), ("ka", "k[!abc]"), ("k]", "k[]]"), ("k[", "k["),
             ("k-", "k[a-]"), ("kc", "k[a-e]"), ("é.md", "?.md"), ("", "*"), ("abc", "a*c*"), ("ABC", "abc")]:
    out["fnmatch"].append([n, p, fnmatch.fnmatch(n, p)])


class Adapter:
    def __init__(self, globs, src):
        self.spec = SimpleNamespace(obs_trunc=50000, proposer_deliverables="contents", leak_globs=tuple(globs))
        self._src = src
    def task_prompt(self, task_id): return f"Do task {task_id}.\nCarefully."
    def task_files(self, task_id): return self._src
    def trajectory(self, run_dir, *, obs_trunc):
        t = (Path(run_dir) / "traj.txt")
        if not t.exists(): raise FileNotFoundError(f"no trajectory in {Path(run_dir).name}")
        return t.read_text()
    def deliverable_files(self, run_dir):
        f = Path(run_dir) / "files.json"
        return json.loads(f.read_text()) if f.exists() else {}
    def deliverable_text(self, run_dir):
        f = Path(run_dir) / "deliv.txt"
        return f.read_text() if f.exists() else ""


def mk(root, files):
    for rel, text in files.items():
        p = Path(root) / rel; p.parent.mkdir(parents=True, exist_ok=True); p.write_text(text)


cases = {
    "full": {"globs": ["./answers/*", ".hidden_key"], "source": {"a.csv": "x,y\n", "answers/key.md": "secret", "sub/hidden_key": "k", "__pycache__/m.pyc": "b", "data/b.txt": "b"},
             "decisions": {"r1": "kept the base", "r2": ""},
             "rollouts": [{"label": "base1", "trajectory": "[ASSISTANT] hi", "deliverable": "memo text"},
                          {"label": "base2", "trajectory": "[ACTION] x()", "deliverable": ""},
                          {"label": "inv1", "trajectory_error": "FileNotFoundError: no trajectory in inv1", "files": {"out/a.csv": "1,2\n" * 400, "b.txt": "é" * 1500}}],
             "harness": {"systemprompt.md": "Be good.", "scripts/x.py": "pass", "scripts/__pycache__/x.cpython.pyc": "b", "skills/s/old.pyc": "b"},
             "library": {"INDEX.md": "# Library\n", "t1/harness/systemprompt.md": "old"}},
    "many": {"globs": [], "rollouts": [{"label": f"r{i}", "trajectory": "t", "deliverable": "d"} for i in range(8)]},
    "bare": {"globs": []},
    "none_ok": {"globs": [], "rollouts": [{"label": "a", "trajectory_error": "E1"}, {"label": "b", "trajectory_error": "E2"}]},
    "leak_harness": {"globs": ["*.key"], "harness": {"systemprompt.md": "x", "notes/a.key": "k"}},
    "leak_library": {"globs": ["answers/*"], "library": {"t/answers/x.md": "a", "t/answers/y.md": "b"}},
    "verdict_name": {"globs": [], "harness": {"skills/deterministic_eval_summary/SKILL.md": "x"}},
    "verdict_body": {"globs": [], "rollouts": [{"label": "r", "trajectory": ("é" * 70) + 'result: "pass_rate": 0.5 ' + "z" * 200, "deliverable": "d"}]},
    "verdict_bin": {"globs": [], "library": {"x.bin": '"pass_rate"', "y.MD": "ok"}},
}
for name, c in cases.items():
    with tempfile.TemporaryDirectory() as d:
        d = Path(d)
        src = d / "src"; mk(src, c.get("source", {}))
        runs = []
        for r in c.get("rollouts", []):
            rd = d / "runs" / r["label"]; rd.mkdir(parents=True)
            if "trajectory" in r: (rd / "traj.txt").write_text(r["trajectory"])
            if "files" in r: (rd / "files.json").write_text(json.dumps(r["files"]))
            if "deliverable" in r: (rd / "deliv.txt").write_text(r["deliverable"])
            runs.append(RunView(r["label"], r["label"], rd, True, True))
        h = d / "harness"; mk(h, c.get("harness", {}))
        lib = d / "lib"; mk(lib, c.get("library", {}))
        if not c.get("library"): lib.mkdir(exist_ok=True)
        ad = Adapter(c["globs"], src if c.get("source") else None)
        try:
            t = C.build(d / "ctx", ad, "t7", runs, harness_dir=h if c.get("harness") else None,
                        library_dir=lib, decisions=c.get("decisions"))
            files = {str(p.relative_to(t.root)): p.read_text() for p in sorted(t.root.rglob("*")) if p.is_file()}
            res = {"files": files, "rollouts": t.rollouts, "deliverables": t.deliverables, "failed": t.failed,
                   "harness_files": t.harness_files, "library": t.library, "source_files": t.source_files,
                   "decisions": t.decisions, "layout": t.layout, "mission": C.mission(t, job="  Improve the harness.\n")}
        except Exception as e:
            res = {"err": str(e)}
        out["contexts"][name] = {"in": c, "out": res}

for name, tree in {"ok": {"a.md": "fine"}, "name": {"z.md": "x", "b/judge_scope_and_deterministic_status.md": "x"},
                   "body": {"skills/s/SKILL.md": "x" * 10 + '"test_pass_rate"' + "y" * 300}, "png": {"a.png": '"pass_rate"'}}.items():
    try: C.assert_tree_has_no_grader_verdicts(tree); out["tree_verdicts"][name] = {"tree": tree, "err": None}
    except ValueError as e: out["tree_verdicts"][name] = {"tree": tree, "err": str(e)}
json.dump(out, sys.stdout, ensure_ascii=False, indent=1)
