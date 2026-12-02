"""apidiff on the golden mini spec and edited copies of it."""
import copy, json, os, subprocess, sys, tempfile, unittest

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
MINI = json.load(open(os.path.join(ROOT, 'tests/ocgen/mini-openapi.json')))
TOOL = os.path.join(ROOT, 'tools/apidiff/apidiff.py')


def run(old, new, bound):
    with tempfile.TemporaryDirectory() as d:
        paths = []
        for n, spec in (('a', old), ('b', new)):
            p = os.path.join(d, n + '.json'); json.dump(spec, open(p, 'w')); paths.append(p)
        bp = os.path.join(d, 'bound.txt'); open(bp, 'w').write('\n'.join(bound))
        r = subprocess.run([sys.executable, TOOL, *paths, '--bound', bp], capture_output=True, text=True)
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


if __name__ == '__main__':
    unittest.main()
