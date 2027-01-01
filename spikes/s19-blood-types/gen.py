#!/usr/bin/env python3
"""gen.py SPEC OUT ROOT... - the API types reachable from ROOT as Blood source (spike s19).

Uses tools/ocgen's reading of the OpenAPI document, so the types are the C generator's:
  struct   -> @derive(std.Json) struct; optional or nullable fields are std.FieldPatch
              (.Unchanged absent, .Clear null, .Set(v))
  enum     -> enum with .Unknown(text)
  union    -> enum chosen by its tag key, with .Unknown(json text)
  json_t * -> ot.Raw (the JSON text)
Also writes ot_root(kind, ...) which decodes root number `kind` and encodes it again."""
import importlib.util, json, os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sp = importlib.util.spec_from_file_location('ocgen', HERE + '/../../tools/ocgen/ocgen.py')
ocgen = importlib.util.module_from_spec(sp); sp.loader.exec_module(ocgen)

KW = set('as break const continue else enum extern fail false fn for if impl in let loop match mut move priv pub '
         'return self Self struct trait true try type use view where while from fails namespace service catch test '
         'and or not is do effect with yield async await static crate mod ref default buf str'.split())


def snake(s):
    s = re.sub(r'([a-z0-9])([A-Z])', r'\1_\2', re.sub(r'[^0-9A-Za-z]+', '_', s)).strip('_').lower() or 'x'
    return ('f_' + s) if s[0].isdigit() else s + '_' if s in KW else s


def pascal(s):
    s = ''.join(p[:1].upper() + p[1:] for p in re.split(r'[^0-9A-Za-z]+', s) if p) or 'X'
    return 'V' + s if s[0].isdigit() else s


def uniq(names):
    seen, out = {}, []
    for n in names:
        seen[n] = seen.get(n, 0) + 1
        out.append(n if seen[n] == 1 else f'{n}{seen[n]}')
    return out


class B:
    def __init__(self, g):
        self.g = g
        self.name = dict(zip(g.order, uniq(['ot.' + pascal(n[3:]) for n in g.order])))

    def ty(self, ct, item=None):
        simple = {'const char *': 'str', 'int64_t': 'ot.Int', 'double': 'f64', 'int': 'bool', 'json_t *': 'ot.Raw'}
        if ct in simple: return simple[ct]
        if ct == 'oc_array':
            i, sub = self.g.split_item(item or 'json_t *')
            return f'Vec<{self.ty(i, sub)}>'
        if ct.startswith('struct '): raise SystemExit('recursive type: ' + ct)
        t = self.g.types[ct]
        if t['kind'] == 'alias': return self.ty(t['target'])
        if t['kind'] == 'array': return self.ty('oc_array', t['item'])
        return self.name[ct]

    def struct(self, n, t):
        o = ['@derive(std.Json)', f'pub struct {self.name[n]} {{']
        for f, c in zip(t['fields'], uniq([snake(f['name']) for f in t['fields']])):
            opt = not f['required'] or f['nullable']
            a = (['omit_empty'] if opt else []) + ([f'rename: {json.dumps(f["name"])}'] if c != f['name'] else [])
            at = f'@std.Json({", ".join(a)}) ' if a else ''
            ty = self.ty(f['ctype'], f['item'])
            o.append(f'    {at}pub {c}: {"std.FieldPatch<" + ty + ">" if opt else ty}')
        return o + ['}']

    def enum(self, n, t):
        b = self.name[n]; vs = list(zip(uniq([pascal(v) for v in t['values']]), map(json.dumps, t['values'])))
        vs = [('Unknown_' if v == 'Unknown' else v, s) for v, s in vs]
        o = [f'pub enum {b} {{'] + [f'    {v}' for v, _ in vs] + ['    Unknown(str)', '}']
        o += [f'impl std.Json for {b} {{', '    fn to_json(x: Self, mut out: [u8], mut at: u64) {',
              '        std.json.put_str(mut out, mut at, match x {']
        o += [f'            .{v} => {s},' for v, s in vs] + ['            .Unknown(s) => s,', '        })', '    }']
        o += self.entry(b) + [f'    fn from_json_at(bytes: [u8], mut at: u64, _depth: u64) -> {b} fails {{ std.json.Bad }} {{',
              '        let s: str = std.json.get_str(bytes, mut at)?', '        match s {']
        return o + [f'            {s} => .{v},' for v, s in vs] + ['            _ => .Unknown(s),', '        }', '    }', '}']

    def entry(self, b):
        return [f'    fn from_json(bytes: [u8], mut at: u64) -> {b} fails {{ std.json.Bad }} {{ std.Json.from_json_at<{b}>(bytes, mut at, 0)? }}',
                f'    fn absent() -> {b} fails {{ std.json.Bad }} {{ fail ot.missing() }}']

    def union(self, n, t):
        b = self.name[n]; vs = list(zip(['Unknown_' if v == 'Unknown' else v for v in uniq([pascal(v['tag']) for v in t['variants']])], t['variants']))
        o = [f'pub enum {b} {{'] + [f'    {v}({self.ty(x["ctype"])})' for v, x in vs] + ['    Unknown(ot.Raw)', '}']
        o += [f'impl std.Json for {b} {{', '    fn to_json(x: Self, mut out: [u8], mut at: u64) {', '        match x {']
        o += [f'            .{v}(y) => std.Json.to_json(y, mut out, mut at),' for v, _ in vs]
        o += ['            .Unknown(y) => std.Json.to_json(y, mut out, mut at),', '        }', '    }'] + self.entry(b)
        o += [f'    fn from_json_at(bytes: [u8], mut at: u64, depth: u64) -> {b} fails {{ std.json.Bad }} {{',
              f'        let tag: str = ot.tag_of(bytes, at, {json.dumps(t["key"])})?', '        match tag {']
        o += [f'            {json.dumps(x["tag"])} => .{v}(std.Json.from_json_at(bytes, mut at, depth)?),' for v, x in vs if not x['prefix']]
        for v, x in vs:
            if x['prefix']:
                o.append(f'            _ if tag.starts_with({json.dumps(x["prefix"])}) => .{v}(std.Json.from_json_at(bytes, mut at, depth)?),')
        return o + ['            _ => .Unknown(std.Json.from_json_at(bytes, mut at, depth)?),', '        }', '    }', '}']

    def emit(self, roots):
        o = ['// GENERATED by spikes/s19-blood-types/gen.py from openapi.json - do not edit.', 'namespace ot;', '']
        for n in self.g.order:
            t = self.g.types[n]
            if t['kind'] in ('struct', 'enum', 'union'): o += getattr(self, t['kind'])(n, t) + ['']
        o += ['/// Decodes root type `kind` from `src` and writes it again into `out`. Returns the length',
              '/// needed (more than out.len: nothing useful written), or -1 when `src` is refused.',
              'pub fn ot.root(kind: i32, src: [u8], mut out: [u8]) -> i64 {', '    match kind {']
        for i, r in enumerate(roots):
            o.append(f'        {i} => ot.again<{self.ty(self.g.named(r))}>(src, mut out),')
        return '\n'.join(o + ['        _ => -2,', '    }', '}', ''])


if __name__ == '__main__':
    g = ocgen.Gen(json.load(open(sys.argv[1])))
    for r in sys.argv[3:]: g.named(r)
    open(sys.argv[2], 'w').write(B(g).emit(sys.argv[3:]))
