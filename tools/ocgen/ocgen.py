#!/usr/bin/env python3
"""ocgen - generate the ocore-c protocol layer from OpenCode's openapi.json.

Usage: ocgen.py upstream/packages/protocol/openapi.json --out ocore/gen [--upstream-tag vX.Y.Z]

Emits (into --out):
  oc_types.h / oc_types.c   C structs + jansson decoders and encoders for components.schemas
  oc_api.h   / oc_api.c     one function per operation (path/query/header/body -> oc_call)
  manifest.json             counts, upstream tag and spec sha256 (CI regenerates and diffs)

Rules (mirroring upstream @opencode/httpapi-codegen and cli-rs):
  * unknown fields ignored on decode; the source object is kept as `json_t *raw`, and
    encoders start from `raw`, so unknown fields survive a decode/encode round trip
  * string enums -> C enum + OC_UNKNOWN (+ raw string)
  * unions with a single-literal discriminator -> tagged struct + <name>_tags[];
    unknown tag -> OC_UNKNOWN + raw (re-encoded unchanged)
  * other unions and records -> json_t * (borrowed from the response document)
  * optional / nullable -> `uint8_t has_<f>` with OC_ABSENT / OC_NULL / OC_PRESENT
  * path, query and header parameters are flattened into one input struct; object query
    parameters become one field per property (deepObject -> name[prop]); JSON bodies are
    passed as json_t * or, for named schemas, as a typed `body_v`; octet-stream bodies
    and responses are raw bytes
"""
import argparse, json, keyword, re, sys
from collections import OrderedDict

C_KEYWORDS = set("""auto break case char const continue default do double else enum extern float for goto if inline int
long register restrict return short signed sizeof static struct switch typedef union unsigned void volatile while
_Bool bool true false NULL errno""".split())


def ident(s):
    s = re.sub(r'[^0-9A-Za-z_]', '_', s)
    if not s or s[0].isdigit():
        s = '_' + s
    return s + '_' if s in C_KEYWORDS else s


class Gen:
    def __init__(self, spec):
        self.spec = spec
        self.S = spec['components']['schemas']
        self.types = OrderedDict()   # cname -> dict(kind=..., ...)
        self.order = []              # emission order (dependencies first)
        self.visiting = set()
        self.stats = {'struct': 0, 'enum': 0, 'union': 0, 'alias': 0, 'opaque': 0, 'array': 0}

    # ---- schema classification ----------------------------------------------------------
    def deref(self, s):
        while '$ref' in s:
            s = self.S[s['$ref'].split('/')[-1]]
        return s

    def strip_null(self, s):
        """anyOf [X, null] -> (X, True). Returns (schema, nullable)."""
        if 'anyOf' in s:
            alts = s['anyOf']
            non = [a for a in alts if a.get('type') != 'null']
            if len(non) == 1:
                return non[0], len(non) != len(alts)
        return s, False

    def literal(self, ps):
        ps = self.deref(ps)
        if 'const' in ps:
            return ps['const']
        if 'enum' in ps and len(ps['enum']) == 1:
            return ps['enum'][0]
        return None

    def union_tag(self, alts):
        alts = [self.deref(a) for a in alts]
        if not alts or any(a.get('type') != 'object' or 'properties' not in a for a in alts):
            return None
        common = set.intersection(*(set(a['properties']) for a in alts))
        for key in sorted(common, key=lambda k: (k != 'type', k)):
            vals = [self.literal(a['properties'][key]) for a in alts]
            lits = [v for v in vals if isinstance(v, str)]
            others = [a for a, v in zip(alts, vals) if not isinstance(v, str)]
            # at most one catch-all variant whose tag is a ^prefix pattern (e.g. "rpc.*")
            if len(set(lits)) == len(lits) and len(others) <= 1 and \
               all(self.pattern_prefix(o['properties'][key]) for o in others):
                return key
        return None

    def pattern_prefix(self, ps):
        ps = self.deref(ps)
        m = re.match(r'^\^((?:[A-Za-z0-9_-]|\\\.)+)', ps.get('pattern', ''))
        return m.group(1).replace('\\.', '.') if m else None

    def ctype(self, s, hint):
        """Return the C type expression for schema s (registering named/inline types)."""
        s, _ = self.strip_null(s)
        if '$ref' in s:
            name = s['$ref'].split('/')[-1]
            return self.named(name)
        return self.inline(s, hint)

    def item_type(self, it, hint):
        """Element type of an array; nested arrays become 'oc_array|<inner element>'."""
        if it is None:
            return 'json_t *'
        ct = self.ctype(it, hint)
        if ct == 'oc_array':
            inner = self.deref(self.strip_null(it)[0]).get('items')
            return 'oc_array|' + self.item_type(inner, hint + '_item')
        return ct

    def named(self, name):
        cname = 'oc_' + ident(name)
        if cname in self.visiting:     # self- or mutually recursive reference: by pointer
            return 'struct ' + cname + ' *'
        if cname not in self.types:
            self.visiting.add(cname)
            self.define(cname, self.S[name])
            self.visiting.discard(cname)
        t = self.types.get(cname)
        if t is None:          # recursive reference still being defined
            return 'struct ' + cname + ' *'
        return t['ref']

    def inline(self, s, hint):
        t = s.get('type')
        if isinstance(t, list):
            return 'json_t *'
        if 'enum' in s and t == 'string':
            if len(s['enum']) == 1:
                return 'const char *'
            cname = 'oc_' + ident(hint)
            if cname not in self.types:
                self.define(cname, s)
            return self.types[cname]['ref']
        if 'const' in s or t == 'string':
            return 'const char *'
        if t == 'integer':
            return 'int64_t'
        if t == 'number':
            return 'double'
        if t == 'boolean':
            return 'int'
        if t == 'null':
            return 'json_t *'
        if t == 'array':
            if 'items' in s:
                self.ctype(s['items'], hint + '_item')
            return 'oc_array'
        if t == 'object' and 'properties' in s and s['properties']:
            cname = 'oc_' + ident(hint)
            if cname not in self.types:
                self.define(cname, s)
            return self.types[cname]['ref']
        if 'anyOf' in s or 'oneOf' in s:
            alts = s.get('anyOf') or s.get('oneOf')
            if self.union_tag(alts):
                cname = 'oc_' + ident(hint)
                if cname not in self.types:
                    self.define(cname, s)
                return self.types[cname]['ref']
            if all(self.deref(a).get('type') == 'string' and 'enum' in self.deref(a) for a in alts):
                return 'const char *'
        return 'json_t *'

    def define(self, cname, s):
        s, _ = self.strip_null(s)
        if '$ref' in s:
            target = self.ctype(s, cname)
            self.types[cname] = dict(kind='alias', ref=target, target=target)
            self.stats['alias'] += 1
            self.order.append(cname)
            return
        t = s.get('type')
        alts = s.get('anyOf') or s.get('oneOf')
        if t == 'string' and 'enum' in s and len(s['enum']) > 1:
            self.types[cname] = dict(kind='enum', ref=cname, values=s['enum'])
            self.stats['enum'] += 1
        elif t == 'object' and s.get('properties'):
            self.types[cname] = dict(kind='struct', ref=cname, fields=[])   # placeholder for recursion
            fields = []
            req = set(s.get('required', []))
            for pname, ps in s['properties'].items():
                inner, nullable = self.strip_null(ps)
                ct = self.ctype(ps, cname[3:] + '_' + pname)
                item = None
                if ct == 'oc_array':
                    it = self.deref(inner).get('items')
                    item = self.item_type(it, cname[3:] + '_' + pname + '_item')
                fields.append(dict(name=pname, c=ident(pname), ctype=ct, item=item,
                                   required=pname in req, nullable=nullable, schema=inner))
            self.types[cname]['fields'] = fields
            self.stats['struct'] += 1
        elif alts and self.union_tag(alts):
            key = self.union_tag(alts)
            self.types[cname] = dict(kind='union', ref=cname, key=key, variants=[])
            variants = []
            for i, a in enumerate(alts):
                tp = self.deref(a)['properties'][key]
                tagv = self.literal(tp)
                prefix = None
                if tagv is None:
                    prefix = self.pattern_prefix(tp)
                    tagv = prefix + '*'
                vt = self.ctype(a, cname[3:] + '_' + ident(tagv))
                variants.append(dict(tag=tagv, c=ident(tagv), ctype=vt, prefix=prefix))
            self.types[cname]['variants'] = variants
            self.stats['union'] += 1
        else:
            ct = self.inline(s, cname[3:] + '_v') if (t != 'object' or s.get('properties')) else 'json_t *'
            if ct == 'oc_array':
                it = s.get('items')
                item = self.item_type(it, cname[3:] + '_item')
                self.types[cname] = dict(kind='array', ref=cname, item=item)
                self.stats['array'] += 1
            else:
                self.types[cname] = dict(kind='alias', ref=cname, target=ct)
                self.stats['alias' if ct != 'json_t *' else 'opaque'] += 1
        self.order.append(cname)

    # ---- decoding -------------------------------------------------------------------------
    def dec_expr(self, ctype, item, j, dst, d=0):
        """C statement decoding json `j` into lvalue `dst` of type ctype; sets rc."""
        if ctype == 'const char *':
            return f'rc = oc_dec_string(a, {j}, &{dst});'
        if ctype == 'int64_t':
            return f'rc = oc_dec_int({j}, &{dst});'
        if ctype == 'double':
            return f'rc = oc_dec_number({j}, &{dst});'
        if ctype == 'int':
            return f'rc = oc_dec_bool({j}, &{dst});'
        if ctype == 'json_t *':
            return f'{dst} = {j}; rc = OC_OK;'
        if ctype == 'oc_array':
            return self.array_dec(item or 'json_t *', j, dst, d)
        if ctype.startswith('struct ') and ctype.endswith('*'):
            base = ctype[len('struct '):-1].strip()
            return (f'{{ {base} *p{d}_ = oc_arena_alloc(a, sizeof *p{d}_); '
                    f'rc = p{d}_ ? {base}_decode(a, {j}, p{d}_) : OC_ENOMEM; {dst} = p{d}_; }}')
        t = self.types.get(ctype)
        if t and t['kind'] == 'alias':
            return self.dec_expr(t['target'], None, j, dst, d)
        return f'rc = {ctype}_decode(a, {j}, &{dst});'

    @staticmethod
    def split_item(item):
        """'oc_array|X' -> ('oc_array', 'X'); 'T' -> ('T', None)."""
        if item.startswith('oc_array|'):
            return 'oc_array', item[len('oc_array|'):]
        return item, None

    def array_dec(self, item, j, dst, d=0):
        n, i, v, e = f'n{d}_', f'i{d}_', f'v{d}_', f'e{d}_'
        item, sub = self.split_item(item)
        return (f'{{ if (!json_is_array({j})) rc = OC_EDECODE; else {{ size_t {n} = json_array_size({j}), {i}; '
                f'{item.rstrip()} *{v} = {n} ? oc_arena_alloc(a, {n} * sizeof *{v}) : NULL; '
                f'rc = ({n} && !{v}) ? OC_ENOMEM : OC_OK; '
                f'for ({i} = 0; {i} < {n} && rc == OC_OK; {i}++) {{ json_t *{e} = json_array_get({j}, {i}); '
                f'{self.dec_expr(item, sub, e, f"{v}[{i}]", d + 1)} }} {dst}.n = {n}; {dst}.items = {v}; }} }}')

    # ---- encoding (new json_t reference, or NULL when there is nothing to send) ----------
    def enc_stmt(self, ctype, item, src, dst, d=0):
        if ctype == 'const char *':
            return f'{dst} = oc_enc_string({src});'
        if ctype == 'int64_t':
            return f'{dst} = json_integer((json_int_t)({src}));'
        if ctype == 'double':
            return f'{dst} = oc_enc_number({src});'
        if ctype == 'int':
            return f'{dst} = json_boolean({src});'
        if ctype == 'json_t *':
            return f'{dst} = {src} ? json_incref({src}) : NULL;'
        if ctype == 'oc_array':
            return self.array_enc(item or 'json_t *', src, dst, d)
        if ctype.startswith('struct ') and ctype.endswith('*'):
            base = ctype[len('struct '):-1].strip()
            return f'{dst} = ({src}) ? {base}_encode({src}) : NULL;'
        t = self.types.get(ctype)
        if t and t['kind'] == 'alias':
            return self.enc_stmt(t['target'], None, src, dst, d)
        return f'{dst} = {ctype}_encode(&({src}));'

    def array_enc(self, item, src, dst, d=0):
        i, v, e, arr = f'i{d}_', f'v{d}_', f'e{d}_', f'arr{d}_'
        item, sub = self.split_item(item)
        return (f'{{ json_t *{arr} = json_array(); {item.rstrip()} const *{v} = ({item.rstrip()} const *)({src}).items; '
                f'size_t {i}; for ({i} = 0; {arr} && {i} < ({src}).n; {i}++) {{ json_t *{e}; '
                f'{self.enc_stmt(item, sub, f"{v}[{i}]", e, d + 1)} '
                f'json_array_append_new({arr}, {e} ? {e} : json_null()); }} {dst} = {arr}; }}')

    # ---- types ----------------------------------------------------------------------------
    def emit_types(self):
        h, c = [], []
        h.append(HEADER)
        h.append('#ifndef OC_TYPES_H\n#define OC_TYPES_H\n#include "oc_rt.h"\n')
        for n in self.order:
            t = self.types[n]
            if t['kind'] in ('struct', 'union'):
                h.append(f'typedef struct {n} {n};')
        h.append('')
        for n in self.order:
            t = self.types[n]
            k = t['kind']
            if k == 'enum':
                vals = ', '.join(f'{n.upper()}_{ident(v).upper()}' for v in t['values'])
                h.append(f'typedef enum {{ {n.upper()}__UNKNOWN = OC_UNKNOWN, {vals} }} {n}_e;')
                h.append(f'typedef struct {{ {n}_e v; const char *raw; }} {n};')
                h.append(f'extern const char *const {n}_names[{len(t["values"])}];')
            elif k == 'alias':
                if t['target'] != n:
                    h.append(f'typedef {t["target"].rstrip()} {n};' if not t['target'].startswith('struct ') else
                             f'typedef {t["target"]} {n};')
            elif k == 'array':
                h.append(f'typedef oc_array {n}; /* of {t["item"].replace("|", " of ").strip()} */')
        h.append('')
        for n in self.order:
            t = self.types[n]
            if t['kind'] == 'struct':
                h.append(f'struct {n} {{\n    json_t *raw;')
                for f in t['fields']:
                    comment = f' /* of {f["item"].replace("|", " of ").strip()} */' if f['ctype'] == 'oc_array' else ''
                    if not f['required'] or f['nullable']:
                        h.append(f'    uint8_t has_{f["c"]};')
                    h.append(f'    {self.field_decl(f["ctype"], f["c"])};{comment}')
                h.append('};')
            elif t['kind'] == 'union':
                h.append(f'struct {n} {{\n    json_t *raw;\n    int tag; /* {n}_TAG_* or OC_UNKNOWN */\n    const char *tag_raw;\n    union {{')
                for v in t['variants']:
                    h.append(f'        {self.field_decl(v["ctype"], v["c"])};')
                h.append('    } u;\n};')
                tags = ', '.join(f'{n.upper()}_TAG_{v["c"].upper()}' for v in t['variants'])
                h.append(f'enum {{ {tags} }};')
                h.append(f'extern const char *const {n}_tags[{len(t["variants"])}];')
        h.append('')
        for n in self.order:
            if self.types[n]['kind'] in ('struct', 'union', 'enum', 'array'):
                h.append(f'int {n}_decode(oc_arena *a, json_t *j, {n} *out);')
                h.append(f'json_t *{n}_encode(const {n} *v);')
        h.append('\n#endif')

        c.append(HEADER)
        c.append('#include "oc_types.h"\n#include <string.h>\n')
        for n in self.order:
            t = self.types[n]
            k = t['kind']
            if k == 'enum':
                names = ', '.join(json.dumps(v) for v in t['values'])
                c.append(f'const char *const {n}_names[{len(t["values"])}] = {{ {names} }};')
                c.append(f'int {n}_decode(oc_arena *a, json_t *j, {n} *out)\n{{\n    int rc = oc_dec_string(a, j, &out->raw);\n'
                         f'    if (rc) return rc;\n    out->v = ({n}_e)oc_enum_lookup({n}_names, {len(t["values"])}, out->raw);\n    return OC_OK;\n}}\n')
                c.append(f'json_t *{n}_encode(const {n} *v)\n{{\n'
                         f'    if (v->v >= 0 && (int)v->v < {len(t["values"])}) return json_string({n}_names[v->v]);\n'
                         f'    return oc_enc_string(v->raw);\n}}\n')
            elif k == 'array':
                c.append(f'int {n}_decode(oc_arena *a, json_t *j, {n} *out)\n{{\n    int rc = OC_OK;\n    '
                         f'{self.array_dec(t["item"], "j", "(*out)")}\n    return rc;\n}}\n')
                c.append(f'json_t *{n}_encode(const {n} *v)\n{{\n    json_t *r = NULL;\n    '
                         f'{self.array_enc(t["item"], "(*v)", "r")}\n    return r;\n}}\n')
            elif k == 'struct':
                c.append(f'int {n}_decode(oc_arena *a, json_t *j, {n} *out)\n{{\n    int rc = OC_OK;\n    json_t *v;\n'
                         f'    (void)a;\n    if (!json_is_object(j)) return OC_EDECODE;\n    out->raw = j;')
                for f in t['fields']:
                    opt = not f['required'] or f['nullable']
                    c.append(f'    v = json_object_get(j, {json.dumps(f["name"])});')
                    if opt:
                        c.append(f'    if (!v) out->has_{f["c"]} = OC_ABSENT;\n    else if (json_is_null(v)) out->has_{f["c"]} = OC_NULL;\n'
                                 f'    else {{ out->has_{f["c"]} = OC_PRESENT; {self.dec_expr(f["ctype"], f["item"], "v", "out->" + f["c"])} if (rc) return rc; }}')
                    else:
                        c.append(f'    if (!v) return OC_EDECODE;\n    {self.dec_expr(f["ctype"], f["item"], "v", "out->" + f["c"])}\n    if (rc) return rc;')
                c.append('    return OC_OK;\n}\n')
                # encode: start from the decoded document so unknown fields survive a round trip;
                # the struct's own fields win.
                c.append(f'json_t *{n}_encode(const {n} *v)\n{{\n    json_t *o = v->raw && json_is_object(v->raw) ? json_deep_copy(v->raw) : json_object();\n'
                         f'    json_t *e;\n    if (!o) return NULL;')
                for f in t['fields']:
                    key = json.dumps(f['name'])
                    enc = self.enc_stmt(f['ctype'], f['item'], 'v->' + f['c'], 'e')
                    if not f['required'] or f['nullable']:
                        c.append(f'    if (v->has_{f["c"]} == OC_ABSENT) json_object_del(o, {key});\n'
                                 f'    else if (v->has_{f["c"]} == OC_NULL) json_object_set_new(o, {key}, json_null());\n'
                                 f'    else {{ {enc} if (e) json_object_set_new(o, {key}, e); }}')
                    else:
                        c.append(f'    {enc}\n    if (e) json_object_set_new(o, {key}, e);')
                c.append('    return o;\n}\n')
            elif k == 'union':
                tagnames = ', '.join(json.dumps(v['tag']) for v in t['variants'])
                c.append(f'const char *const {n}_tags[{len(t["variants"])}] = {{ {tagnames} }};')
                c.append(f'int {n}_decode(oc_arena *a, json_t *j, {n} *out)\n{{\n    int rc = OC_OK;\n    json_t *t;\n'
                         f'    if (!json_is_object(j)) return OC_EDECODE;\n    out->raw = j;\n'
                         f'    t = json_object_get(j, {json.dumps(t["key"])});\n    if (!json_is_string(t)) return OC_EDECODE;\n'
                         f'    out->tag_raw = oc_arena_strdup(a, json_string_value(t));\n    if (!out->tag_raw) return OC_ENOMEM;\n    out->tag = OC_UNKNOWN;')
                for v in sorted(t['variants'], key=lambda v: v['prefix'] is not None):
                    cond = (f'strncmp(out->tag_raw, {json.dumps(v["prefix"])}, {len(v["prefix"])}) == 0' if v['prefix']
                            else f'strcmp(out->tag_raw, {json.dumps(v["tag"])}) == 0')
                    c.append(f'    if ({cond}) {{ out->tag = {n.upper()}_TAG_{v["c"].upper()}; '
                             f'{self.dec_expr(v["ctype"], None, "j", "out->u." + v["c"])} return rc; }}')
                c.append('    return OC_OK; /* unknown variant: tag == OC_UNKNOWN, raw kept */\n}\n')
                c.append(f'json_t *{n}_encode(const {n} *v)\n{{\n    json_t *o = NULL;\n    switch (v->tag) {{')
                for v in t['variants']:
                    c.append(f'    case {n.upper()}_TAG_{v["c"].upper()}: {self.enc_stmt(v["ctype"], None, "v->u." + v["c"], "o")} break;')
                c.append('    default: return v->raw ? json_deep_copy(v->raw) : NULL;\n    }')
                c.append(f'    if (json_is_object(o)) {{\n        const char *tg = v->tag_raw ? v->tag_raw : {n}_tags[v->tag];\n'
                         f'        if (!v->tag_raw && strchr(tg, \'*\')) return o; /* prefix variant built by hand: keep its own tag */\n'
                         f'        json_object_set_new(o, {json.dumps(t["key"])}, json_string(tg));\n    }}\n    return o;\n}}\n')
        return '\n'.join(h) + '\n', '\n'.join(c) + '\n'

    @staticmethod
    def field_decl(ctype, name):
        ct = ctype.rstrip()
        if ct.endswith('*'):
            return f'{ct}{name}' if ct.endswith(' *') else f'{ct} {name}'
        return f'{ct} {name}'

    # ---- operations -----------------------------------------------------------------------
    def query_fields(self, p):
        """(c_field, wire_name) pairs for one query parameter."""
        sch = self.deref(p.get('schema', {}))
        cn = ident(p['name'])
        if sch.get('type') == 'object' and sch.get('properties'):
            deep = p.get('style') == 'deepObject'
            return [(f'{cn}_{ident(k)}', f'{p["name"]}[{k}]' if deep else k) for k in sch['properties']]
        return [(cn, p['name'])]

    def emit_api(self):
        h = [HEADER, '#ifndef OC_API_H\n#define OC_API_H\n#include "oc_types.h"\n']
        c = [HEADER, '#include "oc_api.h"\n#include <string.h>\n']
        ops = 0
        streams = []
        table = []
        for path, items in self.spec['paths'].items():
            for method, op in items.items():
                if not isinstance(op, dict):
                    continue
                ops += 1
                opid = op.get('operationId') or f'{method}_{path}'
                fn = 'ocapi_' + ident(opid.replace('.', '_'))
                inname = fn + '_in'
                pathf, query, headers = [], [], []
                for p in op.get('parameters', []):
                    if p['in'] == 'path':
                        pathf.append(p['name'])
                    elif p['in'] == 'query':
                        query.extend(self.query_fields(p))
                    elif p['in'] == 'header':
                        headers.append((ident(p['name']), p['name']))
                body_ct, body_t = None, None
                if 'requestBody' in op:
                    body_ct, bm = next(iter(op['requestBody']['content'].items()))
                    if body_ct == 'application/json':
                        bt = self.ctype(bm['schema'], opid.replace('.', '_') + '_body')
                        if bt not in ('json_t *', 'oc_array') and not bt.startswith('struct ') and \
                           self.types.get(bt, {}).get('kind') in ('struct', 'union'):
                            body_t = bt
                ok = op['responses'].get('200') or op['responses'].get('201') or op['responses'].get('204') or {}
                content = ok.get('content', {})
                out_t, raw_out = None, False
                if 'text/event-stream' in content:
                    streams.append(opid)
                elif 'application/octet-stream' in content:
                    raw_out = True
                elif 'application/json' in content:
                    ct = self.ctype(content['application/json']['schema'], opid.replace('.', '_') + '_out')
                    out_t = None if ct == 'json_t *' or ct.startswith('struct ') else ct
                h.append(f'/* {method.upper()} {path.replace("*", "%2A")} ({opid}) */')
                h.append(f'typedef struct {inname} {{')
                for name in pathf:
                    h.append(f'    const char *{ident(name)}; /* path */')
                for cn, wire in query:
                    h.append(f'    const char *{cn}; /* query {wire} */')
                for cn, wire in headers:
                    h.append(f'    const char *{cn}; /* header {wire} */')
                if body_ct == 'application/json':
                    h.append('    json_t *body;            /* JSON body (wins over body_v) */')
                    if body_t:
                        h.append(f'    const {body_t} *body_v; /* typed body, encoded when body is NULL */')
                elif body_ct:
                    h.append(f'    const void *raw; size_t raw_len; /* {body_ct} body */')
                if not (pathf or query or headers or body_ct):
                    h.append('    int unused_;')
                h.append(f'}} {inname};')
                sig = f'int {fn}(oc_client *cl, const {inname} *in, oc_arena *a, json_t **doc, '
                if out_t:
                    sig += f'{out_t.rstrip()} *out, '
                if raw_out:
                    sig += 'oc_bytes *bytes, '
                sig += 'oc_err *err)'
                h.append(sig + ';')
                body = [sig, '{', '    oc_buf p = {0};', '    oc_req rq;', '    int first = 1, rc;',
                        '    (void)first; (void)a;', '    memset(&rq, 0, sizeof rq);']
                for seg in re.split(r'(\{[^}]+\})', path):
                    if seg.startswith('{'):
                        f = ident(seg[1:-1])
                        body.append(f'    oc_buf_put_escaped(&p, in->{f} ? in->{f} : "");')
                    elif seg:
                        body.append(f'    oc_buf_put(&p, {json.dumps(seg)});')
                for cn, wire in query:
                    body.append(f'    oc_buf_query(&p, &first, {json.dumps(wire)}, in->{cn});')
                if headers:
                    pairs = ', '.join(f'{json.dumps(w)}, in->{cn}' for cn, w in headers)
                    body.append(f'    const char *hdr[] = {{ {pairs}, NULL }};')
                    body.append('    rq.headers = hdr;')
                body.append(f'    rq.method = "{method.upper()}";\n    rq.path = p.p ? p.p : "";')
                if body_ct == 'application/json':
                    enc = f'in->body_v ? {body_t}_encode(in->body_v) : NULL' if body_t else 'NULL'
                    body.append(f'    rq.json = in->body ? json_incref(in->body) : {enc};')
                elif body_ct:
                    body.append(f'    rq.raw = in->raw; rq.raw_len = in->raw_len; rq.raw_type = {json.dumps(body_ct)};')
                body.append(f'    rc = oc_call(cl, &rq, doc, {"bytes" if raw_out else "NULL"}, err);')
                body.append('    json_decref(rq.json);\n    oc_buf_free(&p);')
                if out_t:
                    body.append('    if (rc == 0 && *doc) {')
                    body.append('        ' + self.dec_expr(out_t, None, '*doc', '(*out)'))
                    body.append('        if (rc) { err->kind = OC_ERR_DECODE; return -1; }')
                    body.append('    }')
                body.append('    return rc;\n}\n')
                c.extend(body)
                dec_fn = enc_fn = 'NULL'
                if out_t:
                    dec_fn, enc_fn = f'opdec_{fn[6:]}', f'openc_{fn[6:]}'
                    tdecl = out_t.rstrip()
                    c.append(f'static int {dec_fn}(oc_arena *a, json_t *j, void *out)\n{{\n    int rc;\n'
                             f'    {tdecl} *o_ = out;\n    {self.dec_expr(out_t, None, "j", "(*o_)")}\n    return rc;\n}}')
                    c.append(f'static json_t *{enc_fn}(const void *v)\n{{\n    json_t *e;\n    const {tdecl} *o_ = v;\n'
                             f'    {self.enc_stmt(out_t, None, "(*o_)", "e")}\n    return e;\n}}\n')
                kind = 'OC_OP_STREAM' if opid in streams else 'OC_OP_BYTES' if raw_out else 'OC_OP_JSON'
                size = f'sizeof({out_t.rstrip()})' if out_t else '0'
                table.append(f'    {{ "{method.upper()}", {json.dumps(path)}, {json.dumps(opid)}, {kind}, {size}, {dec_fn}, {enc_fn} }},')
        h.append('\n/* Every operation, for routing recorded traffic and generic tools. decode/encode are\n'
                 ' * NULL when the 2xx body is not a typed JSON value. */')
        h.append('enum { OC_OP_JSON, OC_OP_BYTES, OC_OP_STREAM };')
        h.append('typedef struct oc_op_info {\n    const char *method, *path, *id;\n    int kind;\n    size_t out_size;\n'
                 '    int (*decode)(oc_arena *a, json_t *j, void *out);\n    json_t *(*encode)(const void *v);\n} oc_op_info;')
        h.append(f'extern const oc_op_info oc_ops[{len(table)}];\n#define OC_OPS_COUNT {len(table)}')
        h.append('\n#endif')
        c.append(f'const oc_op_info oc_ops[{len(table)}] = {{')
        c.extend(table)
        c.append('};')
        return '\n'.join(h) + '\n', '\n'.join(c) + '\n', ops, streams


HEADER = '/* GENERATED by tools/ocgen from openapi.json - do not edit. */'


def main():
    import hashlib, os
    ap = argparse.ArgumentParser()
    ap.add_argument('spec')
    ap.add_argument('--out', required=True)
    ap.add_argument('--upstream-tag', default='', help='recorded in manifest.json')
    args = ap.parse_args()
    raw = open(args.spec, 'rb').read()
    spec = json.loads(raw)
    g = Gen(spec)
    for name in spec['components']['schemas']:
        g.named(name)
    ah, ac, ops, streams = g.emit_api()
    th, tc = g.emit_types()
    os.makedirs(args.out, exist_ok=True)
    files = {'oc_types.h': th, 'oc_types.c': tc, 'oc_api.h': ah, 'oc_api.c': ac}
    for fn, txt in files.items():
        with open(os.path.join(args.out, fn), 'w') as f:
            f.write(txt)
    manifest = dict(spec_title=spec['info']['title'], upstream_tag=args.upstream_tag,
                    spec_sha256=hashlib.sha256(raw).hexdigest(),
                    schemas=len(spec['components']['schemas']),
                    operations=ops, streaming_operations=streams, c_types=len(g.types), kinds=g.stats,
                    files=sorted(files))
    with open(os.path.join(args.out, 'manifest.json'), 'w') as f:
        json.dump(manifest, f, indent=2)
        f.write('\n')
    print(json.dumps({k: v for k, v in manifest.items() if k != 'files'}))


if __name__ == '__main__':
    main()
