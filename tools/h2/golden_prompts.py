"""Golden answers from Harness² prompts.py for the C port (h2/h2_prompts.c).

    python3 tools/h2/golden_prompts.py HARNESS2_CHECKOUT > tests/fixtures-h2/h2_prompts_golden.json
"""
import json, sys
sys.path.insert(0, sys.argv[1])
from harness2.core import prompts as P
from harness2.core.spec import BenchPrompts

benches = {
    "minimal": {"work": "Write a memo."},
    "full": {"work": "  Prepare a quarterly cash-flow workbook from the ledgers in task_folder/.\n",
             "domain_word": "finance team", "inv_levers": "- Use pandas for joins.\n",
             "dom_levers": "  - Reconcile totals to the bank statement.", "yardstick": "A good run checks totals.",
             "deliverable_word": "workbook", "domain_guidance": "Accountants read this {not a slot}.",
             "selection_checks": "Totals must tie out.", "selection_lead": "Prefer the exact file name.",
             "selection_conformance": "value_only"},
    "both": {"work": "Draft a contract été.", "selection_conformance": "both", "domain_word": "legal"},
}
bad = {"measure": {"work": "Maximise the Score."}, "pack": {"work": "x", "prompt_pack": "other"},
       "levers": {"work": "x", "dom_levers": "Read the RUBRIC"}}
out = {"benches": benches, "bad": {}, "prompts": {}}
for name, b in bad.items():
    try: BenchPrompts(**b); out["bad"][name] = None
    except ValueError as e: out["bad"][name] = str(e)
for name, b in benches.items():
    bp = BenchPrompts(**b)
    r = out["prompts"][name] = {}
    for dim in ("INV", "DOM"):
        for (k, i, t) in ((1, 1, None), (3, 2, None), (1, 1, 2), (2, 1, 1)):
            r[f"propose:{dim}:{k}:{i}:{t or 0}"] = P.propose(bp, dim, "opencode", k=k, index=i, round_t=t)
    for k, i in ((1, 1), (2, 2), (4, 1)):
        r[f"aggregate:{k}:{i}"] = P.aggregate(bp, "opencode", k=k, index=i)
    for t, k in ((1, 3), (2, 3), (3, 3), (1, 1)):
        r[f"compose:{t}:{k}"] = P.compose_round(bp, "opencode", t=t, k=k)
    for n, kind, note in ((4, "mixed", ""), (2, "finals", "    context/candidates/<id>/images/  rendered pages\n")):
        r[f"select:{n}:{kind}:{len(note)}"] = {"note": note, "out": P.select(bp, n, kind, note)}
    r["experience"] = P.experience(bp)
json.dump(out, sys.stdout, ensure_ascii=False, indent=1)
