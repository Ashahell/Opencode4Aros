#!/usr/bin/env python3
"""apidiff - what changed in OpenCode's openapi.json between two upstream versions,
and whether any of it breaks what the AROS client uses.

  apidiff.py OLD.json NEW.json [--bound tools/apidiff/bound.txt] [--md report.md]

Classes of change:
  additive  new operations, schemas, optional fields, enum values, event variants
            (the generated decoders already tolerate these: OC_UNKNOWN + raw)
  breaking  removed or moved operations, removed fields, new required request parameters,
            type changes, removed enum values or event variants
Breaking changes are "bound" when they touch an operation or event listed in the bound
file, or a schema reachable from one. Exit status: 0 = nothing bound broke, 1 = a bound
operation or event broke, 2 = usage error.
"""
import argparse, json, sys
from collections import defaultdict

METHODS = ('get', 'post', 'put', 'patch', 'delete')


def ops(spec):
    out = {}
    for path, items in spec['paths'].items():
        for m, op in items.items():
            if m in METHODS and isinstance(op, dict):
                out[op.get('operationId') or f'{m} {path}'] = (m.upper(), path, op)
    return out


def refs(node, acc):
    if isinstance(node, dict):
        r = node.get('$ref')
        if isinstance(r, str):
            acc.add(r.split('/')[-1])
        for v in node.values():
            refs(v, acc)
    elif isinstance(node, list):
        for v in node:
            refs(v, acc)
    return acc


def closure(spec, roots):
    S = spec['components']['schemas']
    seen, todo = set(), list(roots)
    while todo:
        n = todo.pop()
        if n in seen or n not in S:
            continue
        seen.add(n)
        todo.extend(refs(S[n], set()))
    return seen


def event_variants(spec):
    ev = spec['components']['schemas'].get('V2Event', {})
    out = {}
    for alt in ev.get('oneOf') or ev.get('anyOf') or []:
        name = alt.get('$ref', '').split('/')[-1]
        s = spec['components']['schemas'].get(name, alt)
        t = s.get('properties', {}).get('type', {})
        tag = t.get('const') or (t.get('enum') or [None])[0] or ('^' + t['pattern'] if 'pattern' in t else name)
        out[tag] = name
    return out


def kind(s):
    if not isinstance(s, dict):
        return '?'
    if '$ref' in s:
        return 'ref:' + s['$ref'].split('/')[-1]
    if 'anyOf' in s or 'oneOf' in s:
        return 'union'
    return s.get('type', 'any') if not isinstance(s.get('type'), list) else 'multi'


class Report:
    def __init__(self):
        self.items = defaultdict(list)   # (cls) -> [(subject, text)]

    def add(self, cls, subject, text):
        self.items[cls].append((subject, text))


def open_names(alts):
    """(names, other alternatives) of a union that takes any string besides its named values,
    e.g. anyOf [{enum: [chat, image]}, {type: string}]; None for every other union."""
    def bare(x):
        return {k: v for k, v in x.items() if k not in ('title', 'description')}
    if not any(bare(x) == {'type': 'string'} for x in alts):
        return None
    names, rest = set(), []
    for x in alts:
        if set(bare(x)) == {'type', 'enum'} and x['type'] == 'string':
            names |= set(x['enum'])
        else:
            rest.append(x)
    return names, rest


def diff_schema(name, a, b, r):
    if kind(a) != kind(b):
        r.add('breaking', name, f'type {kind(a)} -> {kind(b)}')
        return
    if 'enum' in a or 'enum' in b:
        ea, eb = set(a.get('enum', [])), set(b.get('enum', []))
        for v in sorted(eb - ea):
            r.add('additive', name, f'enum value "{v}" added')
        for v in sorted(ea - eb):
            r.add('breaking', name, f'enum value "{v}" removed')
    pa, pb = a.get('properties', {}), b.get('properties', {})
    ra, rb = set(a.get('required', [])), set(b.get('required', []))
    for p in sorted(set(pb) - set(pa)):
        r.add('breaking' if p in rb else 'additive', name, f'field {p} added' + (' (required)' if p in rb else ''))
    for p in sorted(set(pa) - set(pb)):
        r.add('breaking', name, f'field {p} removed')
    for p in sorted(set(pa) & set(pb)):
        if kind(pa[p]) != kind(pb[p]):
            r.add('breaking', name, f'field {p}: {kind(pa[p])} -> {kind(pb[p])}')
        elif p in ra and p not in rb:
            r.add('breaking', name, f'field {p} no longer required')
        elif p in rb and p not in ra:
            r.add('breaking', name, f'field {p} now required')
    ua, ub = a.get('oneOf') or a.get('anyOf'), b.get('oneOf') or b.get('anyOf')
    if ua is not None and ub is not None:
        na, nb = open_names(ua), open_names(ub)
        if na and nb:       # compare the names one by one: a new one is no break
            for v in sorted(nb[0] - na[0]):
                r.add('additive', name, f'named value "{v}" added')
            for v in sorted(na[0] - nb[0]):
                r.add('breaking', name, f'named value "{v}" removed')
            ua, ub = na[1], nb[1]
        ka = {json.dumps(x, sort_keys=True) for x in ua}
        kb = {json.dumps(x, sort_keys=True) for x in ub}
        if len(kb - ka):
            r.add('additive', name, f'{len(kb - ka)} union alternative(s) added')
        if len(ka - kb):
            r.add('breaking', name, f'{len(ka - kb)} union alternative(s) removed or changed')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('old')
    ap.add_argument('new')
    ap.add_argument('--bound', help='file of operation ids and event types the client uses ("event:" prefix)')
    ap.add_argument('--md', help='write a Markdown report here')
    args = ap.parse_args()
    A, B = json.load(open(args.old)), json.load(open(args.new))
    r = Report()
    oa, ob = ops(A), ops(B)
    for k in sorted(set(ob) - set(oa)):
        r.add('additive', k, f'operation added: {ob[k][0]} {ob[k][1]}')
    for k in sorted(set(oa) - set(ob)):
        r.add('breaking', k, f'operation removed: {oa[k][0]} {oa[k][1]}')
    for k in sorted(set(oa) & set(ob)):
        (ma, pa, xa), (mb, pb, xb) = oa[k], ob[k]
        if (ma, pa) != (mb, pb):
            r.add('breaking', k, f'moved: {ma} {pa} -> {mb} {pb}')
        qa = {p['name']: p for p in xa.get('parameters', [])}
        qb = {p['name']: p for p in xb.get('parameters', [])}
        for n in sorted(set(qb) - set(qa)):
            r.add('breaking' if qb[n].get('required') else 'additive', k,
                  f'parameter {n} added' + (' (required)' if qb[n].get('required') else ''))
        for n in sorted(set(qa) - set(qb)):
            r.add('breaking', k, f'parameter {n} removed')
        ca = refs(xa.get('responses', {}), set()) | refs(xa.get('requestBody', {}), set())
        cb = refs(xb.get('responses', {}), set()) | refs(xb.get('requestBody', {}), set())
        if ca != cb:
            r.add('breaking' if ca - cb else 'additive', k,
                  'schemas used changed: ' + ', '.join(sorted((ca - cb) | (cb - ca))))
    SA, SB = A['components']['schemas'], B['components']['schemas']
    for n in sorted(set(SB) - set(SA)):
        r.add('additive', n, 'schema added')
    for n in sorted(set(SA) - set(SB)):
        r.add('breaking', n, 'schema removed')
    for n in sorted(set(SA) & set(SB)):
        diff_schema(n, SA[n], SB[n], r)
    va, vb = event_variants(A), event_variants(B)
    for t in sorted(set(vb) - set(va)):
        r.add('additive', 'event:' + t, 'event added')
    for t in sorted(set(va) - set(vb)):
        r.add('breaking', 'event:' + t, 'event removed')

    # which breaking changes touch what the client uses
    bound_ops, bound_events = set(), set()
    if args.bound:
        for line in open(args.bound):
            line = line.split('#')[0].strip()
            if line.startswith('event:'):
                bound_events.add(line[6:])
            elif line:
                bound_ops.add(line)
    for k in sorted(bound_ops - set(oa)):
        print(f'  warning: bound operation {k} not in {args.old}')
    for t in sorted(bound_events - set(va)):
        print(f'  warning: bound event {t} not in {args.old}')
    roots = set()
    for k in bound_ops:
        if k in oa:
            roots |= refs(oa[k][2], set())
    for t in bound_events:
        if t in va:
            roots.add(va[t])
    reach = closure(A, roots)
    bound = [(s, t) for s, t in r.items['breaking']
             if s in bound_ops or s in reach or (s.startswith('event:') and s[6:] in bound_events)]

    na, nb = len(r.items['additive']), len(r.items['breaking'])
    head = (f'apidiff {args.old} -> {args.new}: {len(ob)} operations (was {len(oa)}), {len(SB)} schemas '
            f'(was {len(SA)}), {len(vb)} events (was {len(va)}); {na} additive, {nb} breaking, {len(bound)} bound')
    print(head)
    for s, t in bound:
        print(f'  BOUND  {s}: {t}')
    if args.md:
        with open(args.md, 'w') as f:
            f.write(f'# API diff\n\n{head}\n\n')
            for title, rows in (('Breaking, used by the AROS client', bound),
                                ('Breaking, not used', [x for x in r.items['breaking'] if x not in bound]),
                                ('Additive', r.items['additive'])):
                f.write(f'## {title} ({len(rows)})\n\n')
                for s, t in rows:
                    f.write(f'- `{s}`: {t}\n')
                f.write('\n')
    return 1 if bound else 0


if __name__ == '__main__':
    sys.exit(main())
