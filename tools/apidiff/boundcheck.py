#!/usr/bin/env python3
"""boundcheck - keep tools/apidiff/bound.txt complete.

Reads the client's C sources (app/*.c, app/aros/*.c, ocore/src/*.c, worker/*.c; h2/ is
host tooling, not the client), the operation table in ocore/gen/oc_api.c and the event
tags in ocore/gen/oc_types.c (both generated from the pinned upstream API), and bound.txt.
Fails, with file and line, when

  - an operation that an "/api/..." (or "/auth/...") literal can lead to is neither bound nor
    in NOT_USED below; the same for a literal that is a tail of /api/session/{id};
  - a string literal that is exactly an event type of the API is used as one but not bound,
    or is not used as one and has no reason in NOT_EVENT below;
  - an entry of bound.txt is not an operation or event of the pinned API;
  - a path literal meets no operation of the table and is not in RESOLVE below.

A literal does not say which method is used, so a path with several methods needs every one
of them bound or explained. What it cannot see: a client that starts to use an operation
listed in NOT_USED. Exit 0 = complete, 1 = a gap.
"""
import glob
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

CLIENT = ['app/*.c', 'app/aros/*.c', 'ocore/src/*.c', 'worker/*.c']

# Path literals the checker cannot resolve on its own: a path built at run time from a
# prefix plus pieces the caller passes, or a partial prefix. Each entry gives the literal
# exactly as it appears in the sources and the operations it leads to. A literal that is
# not here and matches no operation of the table is an error.
RESOLVE = {
    # app/oc_app.c session_path(): "/api/session/<id><tail>", the tail from the caller
    '/api/session/%s%s': [
        'session.prompt', 'session.interrupt', 'session.permission.reply', 'session.diff',
        'session.revert.stage', 'session.revert.clear', 'session.revert.commit',
        'session.switchAgent', 'session.switchModel', 'session.command',
        'session.form.reply', 'session.form.cancel',
    ],
    # app/oc_app.c oc_app_mcp(): prefix + server name + "/connect" or "/disconnect"
    '/api/experimental/mcp/': ['experimental.mcp.connect', 'experimental.mcp.disconnect'],
    # app/oc_app.c oc_app_set_key(): located() prefix + integration + "/connect/key"
    '/api/integration/': ['integration.connect.key'],
    # app/oc_app.c oc_app_remove_key(): prefix + credential id (DELETE)
    '/api/credential/': ['credential.remove'],
    # app/oc_app.c oc_app_read_file(): prefix + escaped file path
    '/api/fs/read/': ['fs.read'],
}

# Operations that share a path with one the client uses, but with a method it never sends.
NOT_USED = {
    'session.remove': 'no DELETE of a session in the client',
    'session.update': 'no PATCH anywhere in the client',
    'session.permission.create': 'the client only lists and answers permissions',
    'session.form.create': 'the client only lists and answers forms',
    'session.form.get': 'the client reads the list; /form/{id} is only answered or cancelled',
    'shell.create': 'the client only lists shells',
    'experimental.machine.remove': 'the worker only opens the link',
}

# String literals that equal an event type of the API but are not used as event types.
# Each needs a reason; without an entry here such a literal fails the check.
NOT_EVENT = {
    # 'literal': 'why it is not an event type usage',
}


def c_literals(text):
    """Yield (line, value) for every C string literal, skipping comments."""
    out, i, n, line = [], 0, len(text), 1
    while i < n:
        c = text[i]
        if c == '\n':
            line += 1
            i += 1
        elif text.startswith('//', i):
            while i < n and text[i] != '\n':
                i += 1
        elif text.startswith('/*', i):
            i += 2
            while i + 1 < n and not text.startswith('*/', i):
                if text[i] == '\n':
                    line += 1
                i += 1
            i += 2
        elif c == '"':
            j, buf = i + 1, []
            while j < n and text[j] != '"' and text[j] != '\n':
                if text[j] == '\\' and j + 1 < n:
                    buf.append(text[j + 1])
                    j += 2
                else:
                    buf.append(text[j])
                    j += 1
            out.append((line, ''.join(buf)))
            i = j + 1
        else:
            i += 1
    return out


def load_ops():
    """(method, pattern, opid) of the pinned operation table, ocore/gen/oc_api.c."""
    src = open(os.path.join(ROOT, 'ocore/gen/oc_api.c')).read()
    tbl = re.search(r'const oc_op_info oc_ops\[\d+\] = \{(.*?)\n\};', src, re.S)
    if not tbl:
        sys.exit('boundcheck: no oc_ops table in ocore/gen/oc_api.c')
    return re.findall(r'\{\s*"([A-Z]+)",\s*"([^"]+)",\s*"([^"]+)"', tbl.group(1))


def load_events():
    """The event tags of the pinned API, ocore/gen/oc_types.c (oc_V2Event_tags)."""
    src = open(os.path.join(ROOT, 'ocore/gen/oc_types.c')).read()
    m = re.search(r'oc_V2Event_tags\[\d+\] = \{(.*?)\};', src, re.S)
    if not m:
        sys.exit('boundcheck: no oc_V2Event_tags in ocore/gen/oc_types.c')
    return set(re.findall(r'"((?:[^"\\]|\\.)*)"', m.group(1)))


def load_bound():
    """bound.txt as apidiff.py reads it: operation ids and event types, with line numbers."""
    ops, events, entries = set(), set(), []
    path = os.path.join(ROOT, 'tools/apidiff/bound.txt')
    for no, line in enumerate(open(path), 1):
        entry = line.split('#')[0].strip()
        if not entry:
            continue
        if entry.startswith('event:'):
            events.add(entry[6:])
        else:
            ops.add(entry)
        entries.append((no, entry))
    return ops, events, entries


def pattern_rx(pat):
    """An operation pattern as a regex; {param} matches one segment without '/'."""
    out, i = '^', 0
    while i < len(pat):
        if pat[i] == '{':
            j = pat.index('}', i)
            out += '([^/]+)'
            i = j + 1
        else:
            out += re.escape(pat[i])
            i += 1
    return re.compile(out + '$')


def resolve(lit, ops):
    """Operations a path literal leads to: RESOLVE first, then the operation table."""
    if lit in RESOLVE:
        return list(RESOLVE[lit]), 'table'
    p = re.sub(r'^(?:ws)?%s', '', lit)          # "%s/api/event", "ws%s/api/..."
    p = p.split('?', 1)[0]                       # a query string does not change the route
    hits = [opid for m, pat, opid in ops
            if '*' not in pat and pattern_rx(pat).match(p.replace('%s', 'X'))]
    exact = [opid for m, pat, opid in ops if pat == p]
    hits = exact or hits                         # a fixed route wins over one with {param}
    return hits, 'table' if hits else None


def main():
    ops = load_ops()
    events = load_events()
    bound_ops, bound_events, entries = load_bound()
    opids = {opid for _, _, opid in ops}

    errors = []
    n_files = n_lits = n_path = n_ev = 0
    for g in CLIENT:
        for f in sorted(glob.glob(os.path.join(ROOT, g))):
            n_files += 1
            text = open(f).read()
            lines = text.splitlines()
            rel = os.path.relpath(f, ROOT)
            for line, s in c_literals(text):
                n_lits += 1
                if s in events:
                    n_ev += 1
                    where = f'{rel}:{line}'
                    if s in NOT_EVENT:
                        continue
                    if 'strcmp(' not in lines[line - 1] and 'OC_CAT_' not in lines[line - 1]:
                        errors.append(f'{where}: {s!r} equals an event type of the API but is '
                                      f'not used as one; bind it or add it to NOT_EVENT with a reason')
                    elif s not in bound_events:
                        errors.append(f'{where}: event {s!r} is used but not in bound.txt')
                    continue
                if '/api/' in s or '/auth/' in s or re.match(r'^(?:ws)?%s.*(?:/api/|/auth/)', s):
                    n_path += 1
                    hits, how = resolve(s, ops)
                    where = f'{rel}:{line}'
                    if not hits:
                        errors.append(f'{where}: path literal {s!r} matches no operation of the '
                                      f'pinned API and is not in RESOLVE')
                        continue
                    unbound = [o for o in hits if o not in bound_ops and o not in NOT_USED]
                    if unbound:
                        errors.append(f'{where}: {s!r} leads to {", ".join(unbound)}: '
                                      f'bind it, or add it to NOT_USED with a reason')
                elif re.match(r'/[a-z]', s):     # a tail passed to session_path()?
                    for o in resolve('/api/session/%s' + s, ops)[0]:
                        if o not in bound_ops and o not in NOT_USED:
                            errors.append(f'{rel}:{line}: {s!r} after /api/session/<id> leads to {o}: '
                                          f'bind it, or add it to NOT_USED with a reason')

    for no, entry in entries:
        if entry.startswith('event:'):
            if entry[6:] not in events:
                errors.append(f'bound.txt:{no}: event {entry[6:]!r} is not an event of the pinned API')
        elif entry not in opids:
            errors.append(f'bound.txt:{no}: operation {entry!r} is not in the pinned API (ocore/gen/oc_api.c)')

    for o in NOT_USED:
        if o in bound_ops:
            errors.append(f'NOT_USED: {o} is bound, remove it from one of the two')

    print(f'boundcheck: {n_files} client files, {n_lits} string literals '
          f'({n_path} path, {n_ev} event-type), {len(ops)} operations, {len(events)} event types, '
          f'{len(entries)} bound entries ({len(bound_ops)} operations, {len(bound_events)} events)')
    for e in errors:
        print(f'  FAIL {e}')
    if errors:
        print(f'boundcheck: {len(errors)} problem(s)')
        return 1
    print('boundcheck: every operation a path literal leads to is bound or explained, every event literal is '
          'bound or explained, every bound entry is in the pinned API')
    return 0


if __name__ == '__main__':
    sys.exit(main())
