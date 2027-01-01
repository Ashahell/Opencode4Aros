#!/usr/bin/env python3
"""docs.py OUT COUNT ROOT... - test documents: every object in our recorded data, documents made
from the schema of each ROOT, and damaged copies of both (one or two damages each)."""
import copy, glob, json, os, random, sys
from gen import ocgen
R = os.path.dirname(os.path.abspath(__file__)) + '/../../'
seen, base = set(), []
def add(v):
    if isinstance(v, dict):
        s = json.dumps(v, separators=(',', ':'))
        if s not in seen and len(s) < 60000: seen.add(s); base.append(v)
        for x in v.values(): add(x)
    elif isinstance(v, list):
        for x in v: add(x)
def text(t):
    for l in t.split('\n'):
        try: add(json.loads(l[6:] if l.startswith('data: ') else l))
        except ValueError: pass
add(json.load(open(R + 'tests/fixtures/store/folds-2.7.0.json'))['cases'])
for i in json.load(open(R + 'tests/fixtures/server-v2.json'))['interactions']: text(i['response'].get('body') or '')
for f in sorted(glob.glob(R + 'tests/fuzz/corpus/event/*')): text(open(f, errors='replace').read())
base = [b for b in base if '\\u0000' not in json.dumps(b)]
rnd = random.Random(19)
BAD = [None, True, 0, -1, 3.0, 3.5, 1e300, 9007199254740993, 'x', '', [], {}, [None], {'type': 'nope'}, '\u00e9\U0001f600"\\\n']
def spots(v, o):
    for k in (v if isinstance(v, dict) else range(len(v)) if isinstance(v, list) else ()):
        o.append((v, k)); spots(v[k], o)
    return o
g = ocgen.Gen(json.load(open(R + 'upstream/packages/protocol/openapi.json')))
STR = ['', 'a', 'ses_1', 'caf\u00e9 \U0001f600', 'a"b\\c\nd\te/\u0001', 'x' * 300, 'null', '12']
def make(s, d=0):
    """A random document that fits schema s."""
    s = g.deref(s); alts = s.get('anyOf') or s.get('oneOf')
    if alts: return make(rnd.choice(alts), d)
    if 'allOf' in s: return make(s['allOf'][0], d)
    if 'const' in s: return s['const']
    if 'enum' in s: return rnd.choice(s['enum'] + (['brand-new'] if rnd.random() < .1 and len(s['enum']) > 1 else []))
    t = s.get('type')
    if t == 'string': return (g.pattern_prefix(s) or '') + rnd.choice(STR)
    if t == 'integer': return rnd.choice([0, 1, -5, 42, 1796228824719, 9007199254740991, 7.0])
    if t == 'number': return rnd.choice([0, 1, -2, 0.5, 1e-7, 123456.789, 1796228824719])
    if t == 'boolean': return rnd.random() < .5
    if t == 'null': return None
    if t == 'array': return [make(s.get('items', {}), d + 1) for _ in range(rnd.choice([0, 1, 2, 3]) if d < 9 else 0)]
    if t == 'object':
        q = set(s.get('required', [])); o = {k: make(v, d + 1) for k, v in s.get('properties', {}).items() if k in q or rnd.random() < .5}
        if rnd.random() < .1: o['notInTheSpec'] = {'x': [1, None]}
        return o
    return rnd.choice([1, 'any', None, [1, {'a': 2}], {'k': 'v'}])
total, roots = int(sys.argv[2]), sys.argv[3:]
made = [make(g.S[r]) for r in roots for _ in range(total // 2 // len(roots))]
def damage(d):
    d = copy.deepcopy(d)
    for _ in range(rnd.choice([1, 1, 2])):
        s = spots(d, [])
        if not s: return d
        o, k = rnd.choice(s)
        if isinstance(o, dict) and rnd.random() < .3: del o[k]
        else: o[k] = copy.deepcopy(rnd.choice(BAD))
    return d
with open(sys.argv[1], 'w') as f:
    for b in base + made + [damage(rnd.choice(made)) for _ in range(total - len(made))]:
        f.write(json.dumps(b, ensure_ascii=False) + '\n')
print('recorded', len(base), 'made', len(made), 'damaged', total - len(made))
