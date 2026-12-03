"""Golden answers from Harness² tree.py for the C port (h2/h2_tree.c).

    python3 tools/h2/golden_tree.py HARNESS2_CHECKOUT > tests/fixtures-h2/h2_tree_golden.json
"""
import json, sys
sys.path.insert(0, sys.argv[1])
from harness2.core import tree as T
from harness2.substrate.opencode import OPENCODE_SURFACE as S

SK = "---\nname: {n}\ndescription: {d}\n---\nbody\n"
cases = {
    "plain": {"systemprompt.md": "Be careful.", "guardrails.md": "- Use the `fix` skill when tests fail.",
              "skills/fix/SKILL.md": SK.format(n="fix", d="Fix failing tests."),
              "scripts/run_it.py": "print(1)\n", "plugin/gate.ts": "export default {}\n"},
    "untriggered": {"systemprompt.md": "x", "skills/lint/SKILL.md": SK.format(n="lint", d="Lint the code.")},
    "bad_frontmatter": {"systemprompt.md": "uses alpha and beta", "skills/alpha/SKILL.md": "---\nname: other\n---\n",
                        "skills/beta/SKILL.md": "no frontmatter at all"},
    "subagents": {"systemprompt.md": "x", "sub_agents/rev/AGENT.md": "---\ndescription: Reviews.\n---\n",
                  "sub_agents/ok/AGENT.md": "---\nmode: subagent\ndescription: fine\n---\n"},
    "script_refs": {"systemprompt.md": "Run python3 scripts/check.py then python scripts/gone.py and python3 skills/fix/scripts/x.v2.py and python pack.py",
                    "scripts/check.py": "pass\n", "skills/fix/SKILL.md": SK.format(n="fix", d="fix") + "python3 scripts/missing_one.py\n"},
    "over_cap": {"systemprompt.md": "é" * 24001},
    "empty": {},
}
out = {"normalize": {}, "allowed": {}, "validate": {}, "validate_nosub": {}, "autotrigger": {}, "diff": None, "diversity": None}
for p in ["a/b", "./a//", " skills/x/SKILL.md ", "\\a\\b", "/abs", "a/../b", "..", "./././c/"]:
    try: out["normalize"][p] = T.normalize_rel(p)
    except ValueError: out["normalize"][p] = None
for p in ["systemprompt.md", "skills/fix/SKILL.md", "skills/Fix/SKILL.md", "skills/fix/scripts/a.B-1.sh", "skills/fix/scripts/",
          "sub_agents/r/AGENT.md", "scripts/a_1.py", "scripts/A.py", "scripts/.py", "plugin/g-1.ts", "plugin/x/y.ts",
          "tool_descriptions/tool_guidance.md", "README.md", "../systemprompt.md", "skills/-x/SKILL.md"]:
    out["allowed"][p] = T.is_allowed(S, p)
for name, t in cases.items():
    for key, allow in (("validate", True), ("validate_nosub", False)):
        try: out[key][name] = {"ok": T.validate(S, dict(t), allow_subagents=allow)}
        except ValueError as e: out[key][name] = {"err": str(e)}
for name in ("untriggered", "bad_frontmatter", "plain"):
    t = dict(cases[name]); t["skills/zed/SKILL.md"] = "---\nname: zed\ndescription:   Does z things.. \n---\n"
    t["skills/nodesc/SKILL.md"] = "---\nname: nodesc\n---\n"
    fixed = T.autotrigger(S, t)
    out["autotrigger"][name] = {"fixed": fixed, "guardrails": t.get("guardrails.md")}
tight = dict(cases["untriggered"])
out["autotrigger"]["tight"] = {"fixed": T.autotrigger(S, tight, always_on_max=10), "guardrails": tight.get("guardrails.md")}
out["diff"] = T.diff_summary(S, cases["plain"], {**cases["plain"], "guardrails.md": "changed", "scripts/new.py": "x", "plugin/gate.ts": None} if False else
                             {k: v for k, v in {**cases["plain"], "guardrails.md": "changed", "scripts/new.py": "x"}.items() if k != "plugin/gate.ts"})
out["diversity"] = T.diversity({"a": cases["plain"], "b": cases["plain"], "c": cases["untriggered"], "d": {"systemprompt.md": "Be careful.\r\nmore\rlast\n\n"}})
out["cases"] = cases
json.dump(out, sys.stdout, ensure_ascii=False, indent=1)
