"""apidiff on the golden mini spec and edited copies of it."""
import copy, json, os, subprocess, sys, tempfile, unittest

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
MINI = json.load(open(os.path.join(ROOT, 'tests/ocgen/mini-openapi.json')))
TOOL = os.path.join(ROOT, 'tools/apidiff/apidiff.py')


def run(old, new, bound, reviewed=None):
    with tempfile.TemporaryDirectory() as d:
        paths = []
        for n, spec in (('a', old), ('b', new)):
            p = os.path.join(d, n + '.json'); json.dump(spec, open(p, 'w')); paths.append(p)
        bp = os.path.join(d, 'bound.txt'); open(bp, 'w').write('\n'.join(bound))
        more = []
        if reviewed is not None:
            rp = os.path.join(d, 'reviewed.txt'); open(rp, 'w').write(reviewed)
            more = ['--reviewed', rp, '--to', 'v2']
        r = subprocess.run([sys.executable, TOOL, *paths, '--bound', bp, *more], capture_output=True, text=True)
        return r.returncode, r.stdout


class ApiDiff(unittest.TestCase):
    def test_same(self):
        rc, out = run(MINI, MINI, ['item.get'])
        self.assertEqual(rc, 0); self.assertIn('0 additive, 0 breaking, 0 bound', out)

    def test_additive(self):
        b = copy.deepcopy(MINI)
        b['components']['schemas']['Item']['properties']['color'] = {'type': 'string'}
        b['components']['schemas']['Kind']['enum'].append('pipe')
        rc, out = run(MINI, b, ['item.get'])
        self.assertEqual(rc, 0); self.assertIn('2 additive, 0 breaking', out)

    def test_bound_break(self):
        b = copy.deepcopy(MINI)
        del b['components']['schemas']['Item']['properties']['note']
        rc, out = run(MINI, b, ['item.get'])
        self.assertEqual(rc, 1); self.assertIn('BOUND  Item: field note removed', out)

    def test_unbound_break(self):
        b = copy.deepcopy(MINI)
        del b['paths']['/api/blob/{path}']['get']
        rc, out = run(MINI, b, ['item.get'])
        self.assertEqual(rc, 0); self.assertIn('1 breaking, 0 bound', out)

    def open_union(self, names, *rest):
        """The mini spec with Item.kind's schema as a union of named values and REST."""
        s = copy.deepcopy(MINI)
        s['components']['schemas']['Kind'] = {'anyOf': [{'type': 'string', 'enum': names}, *rest]}
        return s

    def test_name_added_to_open_union(self):
        any_string = {'type': 'string'}
        rc, out = run(self.open_union(['a', 'b'], any_string), self.open_union(['a', 'b', 'c'], any_string), ['item.get'])
        self.assertEqual(rc, 0, out); self.assertIn('1 additive, 0 breaking, 0 bound', out)

    def test_name_removed_from_open_union(self):
        any_string = {'type': 'string'}
        rc, out = run(self.open_union(['a', 'b'], any_string), self.open_union(['a'], any_string), ['item.get'])
        self.assertEqual(rc, 1); self.assertIn('BOUND  Kind: named value "b" removed', out)

    def test_open_union_closed(self):
        rc, out = run(self.open_union(['a', 'b'], {'type': 'string'}), self.open_union(['a', 'b']), ['item.get'])
        self.assertEqual(rc, 1); self.assertIn('BOUND  Kind: 1 union alternative(s) removed or changed', out)

    def test_other_alternative_removed_from_open_union(self):
        any_string, num = {'type': 'string'}, {'type': 'number'}
        rc, out = run(self.open_union(['a'], any_string, num), self.open_union(['a', 'b'], any_string), ['item.get'])
        self.assertEqual(rc, 1); self.assertIn('BOUND  Kind: 1 union alternative(s) removed or changed', out)

    def inline(self, change=None):
        """The mini spec with an inline field in Item and inline parts in item.get."""
        s = copy.deepcopy(MINI)
        data = {'type': 'object', 'required': ['id'], 'properties': {
            'id': {'type': 'string'}, 'mode': {'type': 'string', 'enum': ['fast', 'slow']},
            'list': {'type': 'array', 'items': {'type': 'object', 'properties': {'n': {'type': 'integer'}}}},
            'pick': {'anyOf': [{'type': 'null'}, {'type': 'object', 'properties': {'x': {'type': 'string'}}}]}}}
        s['components']['schemas']['Item']['properties']['data'] = data
        op = next(o for p in s['paths'].values() for o in p.values()
                  if isinstance(o, dict) and o.get('operationId') == 'item.get')
        op.setdefault('parameters', []).append(
            {'name': 'order', 'in': 'query', 'schema': {'type': 'string', 'enum': ['asc', 'desc']}})
        op['responses']['418'] = {'content': {'application/json': {
            'schema': {'type': 'object', 'properties': {'why': {'type': 'string'}}}}}}
        if change:
            change(data['properties'], op)
        return s

    def breaks(self, change, text):
        rc, out = run(self.inline(), self.inline(change), ['item.get'])
        self.assertEqual(rc, 1, out); self.assertIn('BOUND  ' + text, out); self.assertIn(' 1 breaking, 1 bound', out)

    def test_inline_breaks(self):
        self.breaks(lambda d, op: d.pop('mode'), 'Item: field data.mode removed')
        self.breaks(lambda d, op: d['mode']['enum'].remove('slow'), 'Item: field data.mode: enum value "slow" removed')
        self.breaks(lambda d, op: d['list']['items']['properties'].pop('n'), 'Item: field data.list[].n removed')
        self.breaks(lambda d, op: d['pick']['anyOf'][1]['properties'].pop('x'), 'Item: field data.pick.x removed')
        self.breaks(lambda d, op: d['id'].update(type='integer'), 'Item: field data.id: string -> integer')
        self.breaks(lambda d, op: d['id'].update(enum=['a']), 'Item: field data.id: now limited to 1 value(s)')
        self.breaks(lambda d, op: d['id'].update(pattern='^x'), 'Item: field data.id: pattern changed')

    def test_operation_breaks(self):
        def order(op):
            return next(p for p in op['parameters'] if p['name'] == 'order')
        self.breaks(lambda d, op: order(op)['schema']['enum'].remove('asc'), 'item.get: parameter order: enum value "asc" removed')
        self.breaks(lambda d, op: order(op).update(required=True), 'item.get: parameter order now required')
        self.breaks(lambda d, op: op['responses'].pop('418'), 'item.get: response 418 removed')
        self.breaks(lambda d, op: op['responses']['418']['content']['application/json']['schema']['properties'].pop('why'),
                    'item.get: response 418.why removed')

    def test_inline_additions_are_no_break(self):
        def change(d, op):
            d['more'] = {'type': 'string'}
            d['mode']['enum'].append('auto')
            d['list']['items']['properties']['m'] = {'type': 'string'}
            d['pick']['anyOf'][1]['properties']['y'] = {'type': 'string'}
            d['id']['description'] = 'words only'
            op['responses']['500'] = {'description': 'new'}
        rc, out = run(self.inline(), self.inline(change), ['item.get'])
        self.assertEqual(rc, 0, out); self.assertIn('5 additive, 0 breaking, 0 bound', out)

    def test_reviewed(self):
        b = copy.deepcopy(MINI)
        del b['components']['schemas']['Item']['properties']['note']
        line = 'Item: field note removed'
        rc, out = run(MINI, b, ['item.get'], f'# why\nv2 | {line} | not read\n')
        self.assertEqual(rc, 0, out)
        self.assertIn('0 bound, 1 reviewed', out); self.assertIn(f'reviewed  {line} (reviewed: not read)', out)
        # another version, another break, or a second break next to the reviewed one: still a stop
        for text in (f'v3 | {line} | not read\n', 'v2 | Item: field id removed | not read\n'):
            rc, out = run(MINI, b, ['item.get'], text)
            self.assertEqual(rc, 1, out); self.assertIn('BOUND  ' + line, out)
        self.assertIn('warning: reviewed break not found in v2: Item: field id removed', out)
        del b['components']['schemas']['Kind']['enum'][0]
        rc, out = run(MINI, b, ['item.get'], f'v2 | {line} | not read\n')
        self.assertEqual(rc, 1, out); self.assertIn('1 bound, 1 reviewed', out)

    def test_reviewed_needs_a_reason(self):
        for text in ('v2 | Item: field note removed\n', 'v2 | Item: field note removed | \n'):
            self.assertEqual(run(MINI, MINI, ['item.get'], text)[0], 2)


if __name__ == '__main__':
    unittest.main()
