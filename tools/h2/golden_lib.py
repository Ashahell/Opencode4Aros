"""Golden answers for the C library port (h2/h2_lib.c) from Harness² library.py.

    python3 tools/h2/golden_lib.py HARNESS2_CHECKOUT > tests/fixtures-h2/h2_lib_golden.json
"""
import json
import re
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, sys.argv[1])
from harness2.core.tree import SurfaceSpec
from harness2.core.library import Library

surface = SurfaceSpec(
    name="opencode",
    always_on=("systemprompt.md", "guardrails.md", "LongTermMEMORY.md",
               "tool_descriptions/tool_guidance.md"),
    always_on_max=24000,
    always_on_cap_reason="every token here competes with the agent's own output budget",
    skill_dir="skills",
    skill_name_rule="must_match",
    trigger_hint=("Fix it by adding a trigger line naming `{name}` to systemprompt.md or "
                  "guardrails.md, e.g. \"When <the situation this skill handles>, load the "
                  "`{name}` skill.\""),
    autotrigger_file="guardrails.md",
    trigger_line="- When {desc}, load the `{name}` skill.\n",
    subagent_requires_mode=True,
    plugin_dir="plugin",
    hooks_file=None,
    hook_events=frozenset(),
    reject_empty_always_on=False,
)

base_tree = {
    "systemprompt.md": "You are careful.\nCheck your work.\n",
    "skills/greet/SKILL.md": "---\nname: greet\ndescription: say hi\n---\nSay hi.\n",
    "scripts/count.py": "print(1)\n",
}

ops = [
    {"op": "add", "task_id": "alpha/1", "tree": dict(base_tree),
     "why": "it greets, and it counts",
     "label": "c1", "run_id": "local-oc-agg2/alpha__1/c1",
     "experience": {"cue": "a task that greets", "lesson": "load the greet skill in systemprompt.md",
                    "evidence": "base1 vs c1: the greeting appeared in c1's rollout",
                    "confidence": "high", "edits": "skills/greet/SKILL.md: added the greet skill\n"}},
    {"op": "add", "task_id": "alpha/2", "tree": dict(base_tree),
     "why": "a stricter guardrail",
     "label": "agg2", "run_id": "local-oc-agg2/alpha__2/agg2",
     "experience": {"cue": "tasks that sum numbers", "lesson": "tighten guardrails.md",
                    "evidence": "base1 vs agg2: no over-long answers", "confidence": "medium"}},
    {"op": "add", "task_id": "beta/1", "tree": dict(base_tree),
     "why": "no lesson supported by the record",
     "label": "c1", "run_id": "local-oc-agg2/beta__1/c1",
     "experience": {"cue": "a task that sums"}},
    {"op": "forget", "task_ids": ["alpha/1"]},
    {"op": "retain", "task_ids": ["alpha/2"]},
]

def record(lib, tmp, task_id=None):
    ddir = re.sub(r"\s*[/\\]\s*", "__", lib.domain).strip() or "unknown"
    base = tmp / ddir
    harnesses = base / "harnesses"
    entries = sorted(p.name for p in harnesses.iterdir()) if harnesses.is_dir() else []
    index = (base / "INDEX.md").read_text() if (base / "INDEX.md").exists() else ""
    exp = None
    if task_id:
        slug = task_id.replace("/", "__")
        ed = harnesses / slug
        md = (ed / "EXPERIENCE.md").read_text() if (ed / "EXPERIENCE.md").exists() else None
        files = {}
        hdir = ed / "harness"
        if hdir.is_dir():
            for p in sorted(hdir.rglob("*")):
                if p.is_file():
                    files[str(p.relative_to(hdir))] = p.read_text()
        exp = {"task_id": task_id, "md": md, "files": files}
    return {"entries": entries, "index": index, "experience": exp}

with tempfile.TemporaryDirectory() as d:
    tmp = Path(d)
    lib = Library(tmp, "testing", surface)
    expect = []
    for op in ops:
        kind = op["op"]
        if kind == "add":
            lib.add(op["task_id"], op["tree"], why=op["why"], label=op["label"],
                    run_id=op["run_id"], experience=op["experience"])
        elif kind == "forget":
            lib.forget(op["task_ids"])
        elif kind == "retain":
            lib.retain(op["task_ids"])
        else:
            raise ValueError(kind)
        expect.append(record(lib, tmp, op.get("task_id")))

json.dump({"domain": "testing", "ops": ops, "expect": expect}, sys.stdout,
          ensure_ascii=False, indent=1)
sys.stdout.write("\n")
