#!/usr/bin/env python3
"""ocgen - generate the ocore-c protocol layer from OpenCode's openapi.json.

Emits (into --out):
  oc_types.h / oc_types.c   C structs + jansson decoders for components.schemas
  oc_api.h   / oc_api.c     one function per operation (path/query/body -> oc_call)
  manifest.json             generated files + counts (CI regenerates and diffs)

Rules (mirroring upstream @opencode/httpapi-codegen and cli-rs):
  * unknown fields ignored; the source object is kept as `json_t *raw`
  * string enums -> C enum + OC_UNKNOWN (+ raw string)
  * unions with a single-literal discriminator -> tagged struct; unknown tag -> OC_UNKNOWN + raw
  * other unions and records -> json_t * (borrowed from the response document)
  * optional / nullable -> `uint8_t has_<f>` with OC_ABSENT / OC_NULL / OC_PRESENT
  * path, query and header fields are flattened into one input struct; JSON body passed as json_t *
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

    def named(self, name):
        cname = 'oc_' + ident(name)
        if cname not in self.types and cname not in self.visiting:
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
                    item = self.ctype(it, cname[3:] + '_' + pname + '_item') if it else 'json_t *'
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
                item = self.ctype(it, cname[3:] + '_item') if it else 'json_t *'
                self.types[cname] = dict(kind='array', ref=cname, item=item)
                self.stats['array'] += 1
            else:
                self.types[cname] = dict(kind='alias', ref=cname, target=ct)
                self.stats['alias' if ct != 'json_t *' else 'opaque'] += 1
        self.order.append(cname)

    # ---- emission -------------------------------------------------------------------------
    def dec_expr(self, ctype, item, j, dst):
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
            return self.array_dec(item or 'json_t *', j, dst)
        if ctype.startswith('struct ') and ctype.endswith('*'):
            base = ctype[len('struct '):-1].strip()
            return (f'{{ {base} *p_ = oc_arena_alloc(a, sizeof *p_); rc = p_ ? {base}_decode(a, {j}, p_) : OC_ENOMEM; '
                    f'{dst} = p_; }}')
        t = self.types.get(ctype)
        if t and t['kind'] == 'alias':
            return self.dec_expr(t['target'], None, j, dst)
        return f'rc = {ctype}_decode(a, {j}, &{dst});'

    def array_dec(self, item, j, dst):
        return (f'{{ if (!json_is_array({j})) rc = OC_EDECODE; else {{ size_t n_ = json_array_size({j}), i_; '
                f'{item.rstrip()} *v_ = n_ ? oc_arena_alloc(a, n_ * sizeof *v_) : NULL; rc = (n_ && !v_) ? OC_ENOMEM : OC_OK; '
                f'for (i_ = 0; i_ < n_ && rc == OC_OK; i_++) {{ json_t *e_ = json_array_get({j}, i_); '
                f'{self.dec_expr(item, None, "e_", "v_[i_]")} }} {dst}.n = n_; {dst}.items = v_; }} }}')

    def emit_types(self):
        h, c = [], []
        h.append('/* GENERATED by tools/ocgen from openapi.json - do not edit. */')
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
                h.append(f'typedef oc_array {n}; /* of {t["item"].strip()} */')
        h.append('')
        # structs/unions after enums/aliases; pointer-to-struct for recursion keeps order safe
        for n in self.order:
            t = self.types[n]
            if t['kind'] == 'struct':
                h.append(f'struct {n} {{\n    json_t *raw;')
                for f in t['fields']:
                    comment = f' /* of {f["item"].strip()} */' if f['ctype'] == 'oc_array' else ''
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
        h.append('')
        for n in self.order:
            if self.types[n]['kind'] in ('struct', 'union', 'enum', 'array'):
                h.append(f'int {n}_decode(oc_arena *a, json_t *j, {n} *out);')
        h.append('\n#endif')

        c.append('/* GENERATED by tools/ocgen from openapi.json - do not edit. */')
        c.append('#include "oc_types.h"\n#include <string.h>\n')
        for n in self.order:
            t = self.types[n]
            k = t['kind']
            if k == 'enum':
                names = ', '.join(json.dumps(v) for v in t['values'])
                c.append(f'const char *const {n}_names[{len(t["values"])}] = {{ {names} }};')
                c.append(f'int {n}_decode(oc_arena *a, json_t *j, {n} *out)\n{{\n    int rc = oc_dec_string(a, j, &out->raw);\n'
                         f'    if (rc) return rc;\n    out->v = ({n}_e)oc_enum_lookup({n}_names, {len(t["values"])}, out->raw);\n    return OC_OK;\n}}\n')
            elif k == 'array':
                c.append(f'int {n}_decode(oc_arena *a, json_t *j, {n} *out)\n{{\n    int rc = OC_OK;\n    '
                         f'{self.array_dec(t["item"], "j", "(*out)")}\n    return rc;\n}}\n')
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
            elif k == 'union':
                c.append(f'int {n}_decode(oc_arena *a, json_t *j, {n} *out)\n{{\n    int rc = OC_OK;\n    json_t *t;\n'
                         f'    if (!json_is_object(j)) return OC_EDECODE;\n    out->raw = j;\n'
                         f'    t = json_object_get(j, {json.dumps(t["key"])});\n    if (!json_is_string(t)) return OC_EDECODE;\n'
                         f'    out->tag_raw = oc_arena_strdup(a, json_string_value(t));\n    out->tag = OC_UNKNOWN;')
                for v in sorted(t['variants'], key=lambda v: v['prefix'] is not None):
                    cond = (f'strncmp(out->tag_raw, {json.dumps(v["prefix"])}, {len(v["prefix"])}) == 0' if v['prefix']
                            else f'strcmp(out->tag_raw, {json.dumps(v["tag"])}) == 0')
                    c.append(f'    if ({cond}) {{ out->tag = {n.upper()}_TAG_{v["c"].upper()}; '
                             f'{self.dec_expr(v["ctype"], None, "j", "out->u." + v["c"])} return rc; }}')
                c.append('    return OC_OK; /* unknown variant: tag == OC_UNKNOWN, raw kept */\n}\n')
        return '\n'.join(h) + '\n', '\n'.join(c) + '\n'

    @staticmethod
    def field_decl(ctype, name):
        ct = ctype.rstrip()
        if ct.endswith('*'):
            return f'{ct}{name}' if ct.endswith(' *') else f'{ct} {name}'
        return f'{ct} {name}'

    # ---- operations -----------------------------------------------------------------------
    def emit_api(self):
        h = ['/* GENERATED by tools/ocgen from openapi.json - do not edit. */',
             '#ifndef OC_API_H\n#define OC_API_H\n#include "oc_types.h"\n']
        c = ['/* GENERATED by tools/ocgen from openapi.json - do not edit. */',
             '#include "oc_api.h"\n#include <string.h>\n']
        ops = 0
        streams = []
        for path, items in self.spec['paths'].items():
            for method, op in items.items():
                if not isinstance(op, dict):
                    continue
                ops += 1
                opid = op.get('operationId') or f'{method}_{path}'
                fn = 'ocapi_' + ident(opid.replace('.', '_'))
                params = op.get('parameters', [])
                inname = fn + '_in'
                fields = []
                for p in params:
                    fields.append((p['in'], p['name'], ident(p['name'])))
                has_body = 'requestBody' in op
                ok = op['responses'].get('200') or op['responses'].get('201') or op['responses'].get('204') or {}
                content = ok.get('content', {})
                out_t = None
                if 'text/event-stream' in content:
                    streams.append(opid)
                elif 'application/json' in content:
                    sch = content['application/json']['schema']
                    ct = self.ctype(sch, opid.replace('.', '_') + '_out')
                    out_t = None if ct in ('json_t *',) else ct
                h.append(f'/* {method.upper()} {path.replace("*", "%2A")} ({opid}) */')
                h.append(f'typedef struct {inname} {{')
                for where, name, cn in fields:
                    h.append(f'    const char *{cn}; /* {where} */')
                if has_body:
                    h.append('    json_t *body;')
                if not fields and not has_body:
                    h.append('    int unused_;')
                h.append(f'}} {inname};')
                sig = f'int {fn}(oc_client *cl, const {inname} *in, oc_arena *a, json_t **doc, '
                sig += (f'{out_t.rstrip()} *out, oc_err *err)' if out_t and not out_t.startswith('struct ') else 'oc_err *err)')
                h.append(sig + ';')
                body = [sig, '{', '    oc_buf p = {0};', '    int first = 1, rc;', '    (void)first; (void)a;']
                for seg in re.split(r'(\{[^}]+\})', path):
                    if seg.startswith('{'):
                        body.append(f'    oc_buf_put_escaped(&p, in->{ident(seg[1:-1])} ? in->{ident(seg[1:-1])} : "");')
                    elif seg:
                        body.append(f'    oc_buf_put(&p, {json.dumps(seg)});')
                for where, name, cn in fields:
                    if where == 'query':
                        body.append(f'    oc_buf_query(&p, &first, {json.dumps(name)}, in->{cn});')
                body.append(f'    rc = oc_call(cl, "{method.upper()}", &p, {"in->body" if has_body else "NULL"}, doc, err);')
                body.append('    oc_buf_free(&p);')
                if out_t and not out_t.startswith('struct '):
                    body.append('    if (rc == 0 && *doc) {')
                    body.append('        ' + self.dec_expr(out_t, None, '*doc', '(*out)'))
                    body.append('        if (rc) { err->kind = OC_ERR_DECODE; return -1; }')
                    body.append('    }')
                body.append('    return rc;\n}\n')
                c.extend(body)
        h.append('\n#endif')
        return '\n'.join(h) + '\n', '\n'.join(c) + '\n', ops, streams


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('spec')
    ap.add_argument('--out', required=True)
    args = ap.parse_args()
    spec = json.load(open(args.spec))
    g = Gen(spec)
    for name in spec['components']['schemas']:
        g.named(name)
    ah, ac, ops, streams = g.emit_api()
    th, tc = g.emit_types()
    import os
    os.makedirs(args.out, exist_ok=True)
    files = {'oc_types.h': th, 'oc_types.c': tc, 'oc_api.h': ah, 'oc_api.c': ac}
    for fn, txt in files.items():
        with open(os.path.join(args.out, fn), 'w') as f:
            f.write(txt)
    manifest = dict(spec_title=spec['info']['title'], schemas=len(spec['components']['schemas']),
                    operations=ops, streaming_operations=streams, c_types=len(g.types), kinds=g.stats,
                    files=sorted(files))
    with open(os.path.join(args.out, 'manifest.json'), 'w') as f:
        json.dump(manifest, f, indent=2)
    print(json.dumps(manifest, indent=2))


if __name__ == '__main__':
    main()
