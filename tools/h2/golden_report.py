"""Golden answers for the C report port (h2/h2_report.c) from Harness² report.py.

    python3 tools/h2/golden_report.py HARNESS2_CHECKOUT > tests/fixtures-h2/h2_report_golden.json
"""
import json
import sys

sys.path.insert(0, sys.argv[1])
from harness2.core.judge import Scored
from harness2.core.report import summarise, render

rows = [
    Scored(task_id="t1", mode="agg", k=2, label="agg2", run_id="r/agg2", chosen_is_base=False,
           n_passed=4, n_criteria=4, all_pass=True, raw={"metric": "points"}),
    Scored(task_id="t2", mode="agg", k=2, label="agg1", run_id="r/agg1", chosen_is_base=False,
           n_passed=0, n_criteria=4, all_pass=False, raw={"metric": "criteria"}),
    Scored(task_id="t3", mode="agg", k=2, label="agg2", run_id="r/agg2", chosen_is_base=False,
           n_passed=None, n_criteria=None, all_pass=False, raw={}),
    Scored(task_id="t1", mode="seq", k=2, label="c2", run_id="r/c2", chosen_is_base=False,
           n_passed=3, n_criteria=4, all_pass=False, raw={"metric": "points"}),
    Scored(task_id="t2", mode="seq", k=2, label="c1", run_id="r/c1", chosen_is_base=False,
           n_passed=2, n_criteria=2, all_pass=True, raw={"metric": "criteria"}),
    Scored(task_id="t3", mode="seq", k=2, label="c2", run_id="r/c2", chosen_is_base=False,
           n_passed=None, n_criteria=None, all_pass=False, raw={}),
    Scored(task_id="t1", mode="agg", k=1, label="agg1", run_id="r/agg1", chosen_is_base=False,
           n_passed=1, n_criteria=1, all_pass=True, raw={}),
    Scored(task_id="t1", mode="seq", k=1, label="c1", run_id="r/c1", chosen_is_base=False,
           n_passed=1, n_criteria=1, all_pass=True, raw={}),
]

def as_dict(r):
    return {"task_id": r.task_id, "mode": r.mode, "k": r.k, "label": r.label,
            "run_id": r.run_id, "chosen_is_base": r.chosen_is_base, "n_passed": r.n_passed,
            "n_criteria": r.n_criteria, "all_pass": r.all_pass, "graded": r.graded,
            "frac": r.frac, "raw": r.raw}

fell_back = {"seq|2": 1}
usd = {"seq|2": 3.25, "agg|2": 1.5}
# Python's summarise keys fell_back/usd by (mode, k) tuples; JSON round-trips them as
# "<mode>|<k>" strings, which is the contract the C port implements. Compute the
# expected summaries with tuple keys so they match the C port's string-key lookups.
fb_t, usd_t = {}, {}
for key in set(fell_back) | set(usd):
    mode, k = key.split("|")
    if key in fell_back: fb_t[(mode, int(k))] = fell_back[key]
    if key in usd: usd_t[(mode, int(k))] = usd[key]
summaries = summarise(rows, fell_back=fb_t, usd=usd_t)
out = {"rows": [as_dict(r) for r in rows],
       "fell_back": fell_back,
       "usd": usd,
       "bench": "local",
       "title": "Harness² sweep on local",
       "summaries": [s.__dict__ for s in summaries],
       "render": render(summaries, title="Harness² sweep on local", bench="local")}
json.dump(out, sys.stdout, ensure_ascii=False, indent=1)
sys.stdout.write("\n")
