"""Golden answers from Harness² opencode.py / jobbench.py for the C port (h2/h2_oc.c).

    python3 tools/h2/golden_oc.py HARNESS2_CHECKOUT > tests/fixtures-h2/h2_oc_golden.json
"""
import json, sys, tempfile
from pathlib import Path
sys.path.insert(0, sys.argv[1])
from harness2.substrate import opencode as O
from harness2.benchmarks import jobbench as J

SK = "---\nname: {n}\ndescription: {d}\n---\nbody\n"
slots = {"domain_focus": "Finance", "date": "2026-12-03", "n": 3, "none": None}
trees = {
    "full": {
        "systemprompt.md": "<!-- c1 -->\nYou work on {{ domain_focus }} on {{date}}; {{ missing }} {{ n }} {{none}} {single} {{ a b }}.\n<!-- open",
        "guardrails.md": "  - Use the `fix` skill when tests fail.\n<!-- note -->",
        "tool_descriptions/tool_guidance.md": "<!-- only a comment -->",
        "LongTermMEMORY.md": "Remember this.\n",
        "skills/fix/SKILL.md": SK.format(n="fix", d="  Fix failing tests.  "),
        "skills/fix/scripts/x.sh": "echo x\n",
        "skills/nodesc/SKILL.md": "---\nname: nodesc\n---\n",
        "sub_agents/rev/AGENT.md": "---\ndescription: Reviews.\n---\nReview it.\n",
        "sub_agents/ok/AGENT.md": "---\nmode:   subagent\ndescription: fine\n---\n",
        "sub_agents/bare/AGENT.md": "Just text.\n",
        "sub_agents/indent/AGENT.md": "  ---\ndescription: odd\n---\n",
        "scripts/run_it.py": '\n  """Run it all — the long way round. ' + "x" * 130 + '\n"""\n',
        "scripts/b.py": "'''Second.'''\n",
        "scripts/c.py": '"""\nno first line\n"""\n',
        "scripts/_private.py": '"""hidden"""\n',
        "plugin/gate.ts": "export default {}\n",
        "plugin/_off.ts": "x\n",
    },
    "empty": {},
    "comments_only": {"systemprompt.md": "<!-- a -->\n\n<!-- b -->", "guardrails.md": "   \n"},
    "memory_only": {"LongTermMEMORY.md": "Fact one."},
    "braces": {"systemprompt.md": "Use {% raw %} here.", "skills/s/SKILL.md": SK.format(n="s", d="Plain.")},
    "placeholder_twice": {"systemprompt.md": "Do {{ instruction }} now."},
    "hash": {"guardrails.md": "Never {# this"},
}
out = {"slots": slots, "trees": trees, "body": {}, "workspace": {}, "prompt": {}, "jinja": {}}
for name, t in trees.items():
    with tempfile.TemporaryDirectory() as d:
        st, rd = Path(d) / "staged", Path(d) / "render"
        for rel, text in t.items():
            (st / rel).parent.mkdir(parents=True, exist_ok=True)
            (st / rel).write_text(text, encoding="utf-8")
        st.mkdir(exist_ok=True)
        out["body"][name] = J.compose_agent_body(st, slots)
        J.render_opencode_tree(st, rd, slots)
        out["workspace"][name] = {str(p.relative_to(rd)): p.read_text(encoding="utf-8") for p in sorted(rd.rglob("*")) if p.is_file()}
        c = O.compose_prompt(st)
        out["prompt"][name] = c
        try: O.assert_jinja_safe(c); out["jinja"][name] = None
        except ValueError as e: out["jinja"][name] = str(e)
for extra in ("x {{ instruction }} y", "{{ instruction }}\n\n  ", ""):
    try: O.assert_jinja_safe(extra); out["jinja"]["extra:" + extra] = None
    except ValueError as e: out["jinja"]["extra:" + extra] = str(e)

E = lambda **k: json.dumps(k, ensure_ascii=False)
events = "\n".join([
    "not json", "", "  " + E(type="step_start", part={"type": "step-start"}),
    E(type="text", part={"type": "text", "text": "Hello é world " + "y" * 50}),
    E(type="text", part={"type": "text", "text": "   "}),
    E(type="reasoning", part={"type": "reasoning", "text": "think\x00ing"}),
    E(type="tool_use", part={"type": "tool", "tool": "bash", "state": {"status": "completed", "input": {"command": "ls -la", "n": 1.5, "big": 1e20, "small": 1e-7, "f": False, "z": None, "u": "☃"}, "output": "a\nb"}}),
    E(type="tool_use", part={"type": "tool", "tool": "read", "state": {"status": "error", "input": {}, "error": "no such file"}}),
    E(type="tool_use", part={"type": "tool", "state": {"status": "error", "input": {"p": 1}, "error": {"code": 2, "ok": True, "it's": "x"}}}),
    E(type="tool_use", part={"type": "tool", "name": "edit", "state": {"status": "running"}, "output": ""}),
    E(type="tool_use", part={"type": "tool", "state": {"status": "completed", "input": [1, 2.0, "x"], "output": {"k": [1, None]}}}),
    E(type="tool_call", tool="evtool", input="raw args", output=0),
    E(type="tool-invocation", toolInvocation={"toolName": "inv"}, args={"a": "b"}),
    E(type="error", error={"name": "APIError", "data": {"message": "rate limited"}}),
    E(type="error", error={"message": "plain é"}),
    E(type="error", error={"name": "Unknown", "data": {}, "x": "é" * 400}),
    E(part="notadict", type="text", text="top-level text"),
    E(part={"type": None}, type="text", text="none type"),
    "[1,2]", "{broken",
]) + "\r\n" + E(type="text", part={"type": "text", "text": "after crlf"}) + " " + E(type="text", part={"type": "text", "text": "x"})
out["events"] = events
out["render"] = {}
for k, (obs, mx, args) in {"default": (2000, 100000, 400), "tight": (10, 300, 12), "noclip": (0, 50, 0), "zero": (5, 0, 5)}.items():
    p = Path(tempfile.mkdtemp()) / "ev.jsonl"
    p.write_text(events, encoding="utf-8")
    out["render"][k] = {"obs": obs, "max": mx, "args": args, "out": O.render_events(p, obs_trunc=obs, max_chars=mx, args_trunc=args)}
p.write_text("nothing here\n", encoding="utf-8")
out["render_empty"] = O.render_events(p, obs_trunc=10, max_chars=10)
out["dumps"] = [[v, json.dumps(v, ensure_ascii=False)] for v in [{"a": 1, "b": [True, None, 0.1, 100.0, 1e16, 12345.678, -0.0, 3e-5]}, "q\"\\\n\t\x01é", [], {}]]
json.dump(out, sys.stdout, ensure_ascii=False, indent=1)
