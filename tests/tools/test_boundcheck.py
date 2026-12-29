"""boundcheck on the real tree, and on small made-up trees that must fail it."""
import os, shutil, subprocess, sys, tempfile, unittest

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
TOOL = os.path.join(ROOT, 'tools/apidiff/boundcheck.py')

API = '''const oc_op_info oc_ops[1] = {
    { "GET", "/api/thing", "thing.get", OC_OP_JSON, 0, NULL, NULL },
};
'''
TYPES = 'const char *const oc_V2Event_tags[1] = { "made.up.event" };\n'
NOOPS = 'const oc_op_info oc_ops[0] = {\n};\n'


def run(tree):
    """Copy the real boundcheck.py into the tree and run it there."""
    os.makedirs(os.path.join(tree, 'tools/apidiff'), exist_ok=True)
    shutil.copy(TOOL, os.path.join(tree, 'tools/apidiff/boundcheck.py'))
    r = subprocess.run([sys.executable, '-I', os.path.join(tree, 'tools/apidiff/boundcheck.py')],
                       capture_output=True, text=True)
    return r.returncode, r.stdout + r.stderr


def write(tree, rel, text):
    p = os.path.join(tree, rel)
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, 'w') as f:
        f.write(text)


class BoundCheck(unittest.TestCase):
    def test_real_tree(self):
        r = subprocess.run([sys.executable, '-I', TOOL], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertIn('boundcheck:', r.stdout)

    def test_unbound_path_literal(self):
        with tempfile.TemporaryDirectory() as d:
            write(d, 'ocore/gen/oc_api.c', API)
            write(d, 'ocore/gen/oc_types.c', 'const char *const oc_V2Event_tags[0] = {};\n')
            write(d, 'app/x.c', 'const char *p = "/api/thing";\n')
            write(d, 'tools/apidiff/bound.txt', '# nothing bound\n')
            rc, out = run(d)
            self.assertEqual(rc, 1)
            self.assertIn('app/x.c:1', out)
            self.assertIn('thing.get', out)

    def test_one_unbound_method_of_a_path(self):
        two = API.replace('};', '    { "POST", "/api/thing", "thing.create", OC_OP_JSON, 0, NULL, NULL },\n};')
        with tempfile.TemporaryDirectory() as d:
            write(d, 'ocore/gen/oc_api.c', two)
            write(d, 'ocore/gen/oc_types.c', 'const char *const oc_V2Event_tags[0] = {};\n')
            write(d, 'app/x.c', 'const char *p = "/api/thing";\n')
            write(d, 'tools/apidiff/bound.txt', 'thing.get\n')
            rc, out = run(d)
            self.assertEqual(rc, 1, out)
            self.assertIn('thing.create', out)

    def test_unbound_session_tail(self):
        op = API.replace('/api/thing', '/api/session/{id}/fork').replace('thing.get', 'session.fork')
        with tempfile.TemporaryDirectory() as d:
            write(d, 'ocore/gen/oc_api.c', op)
            write(d, 'ocore/gen/oc_types.c', 'const char *const oc_V2Event_tags[0] = {};\n')
            write(d, 'app/x.c', 'void f(void) { session_path(p, n, id, "/fork"); }\n')
            write(d, 'tools/apidiff/bound.txt', '# nothing bound\n')
            rc, out = run(d)
            self.assertEqual(rc, 1, out)
            self.assertIn('session.fork', out)

    def test_unbound_event_literal(self):
        with tempfile.TemporaryDirectory() as d:
            write(d, 'ocore/gen/oc_api.c', NOOPS)
            write(d, 'ocore/gen/oc_types.c', TYPES)
            write(d, 'app/x.c', 'int f(const char *type) { return !strcmp(type, "made.up.event"); }\n')
            write(d, 'tools/apidiff/bound.txt', '# nothing bound\n')
            rc, out = run(d)
            self.assertEqual(rc, 1)
            self.assertIn('app/x.c:1', out)
            self.assertIn("event 'made.up.event' is used but not in bound.txt", out)

    def test_stale_bound_entries(self):
        with tempfile.TemporaryDirectory() as d:
            write(d, 'ocore/gen/oc_api.c', API)
            write(d, 'ocore/gen/oc_types.c', TYPES)
            write(d, 'app/x.c', 'const char *p = "/api/thing";\n')
            write(d, 'tools/apidiff/bound.txt', 'thing.get\nevent:made.up.event\nno.such.op\nevent:no.such.event\n')
            rc, out = run(d)
            self.assertEqual(rc, 1)
            self.assertIn("operation 'no.such.op' is not in the pinned API", out)
            self.assertIn("event 'no.such.event' is not an event of the pinned API", out)
            self.assertIn('bound.txt:3', out)
            self.assertIn('bound.txt:4', out)

    def test_unresolved_path_literal(self):
        with tempfile.TemporaryDirectory() as d:
            write(d, 'ocore/gen/oc_api.c', API)
            write(d, 'ocore/gen/oc_types.c', 'const char *const oc_V2Event_tags[0] = {};\n')
            write(d, 'app/x.c', 'const char *p = "/api/nope/deep";\n')
            write(d, 'tools/apidiff/bound.txt', 'thing.get\n')
            rc, out = run(d)
            self.assertEqual(rc, 1)
            self.assertIn('app/x.c:1', out)
            self.assertIn("matches no operation of the pinned API and is not in RESOLVE", out)

    def test_event_name_not_used_as_event(self):
        with tempfile.TemporaryDirectory() as d:
            write(d, 'ocore/gen/oc_api.c', NOOPS)
            write(d, 'ocore/gen/oc_types.c', 'const char *const oc_V2Event_tags[1] = { "dual.use" };\n')
            write(d, 'app/x.c', 'const char *label = "dual.use";\n')
            write(d, 'tools/apidiff/bound.txt', '# nothing bound\n')
            rc, out = run(d)
            self.assertEqual(rc, 1)
            self.assertIn('app/x.c:1', out)
            self.assertIn("not used as one; bind it or add it to NOT_EVENT with a reason", out)

    def test_complete_tree_passes(self):
        with tempfile.TemporaryDirectory() as d:
            write(d, 'ocore/gen/oc_api.c', API)
            write(d, 'ocore/gen/oc_types.c', TYPES)
            write(d, 'app/x.c', 'const char *p = "/api/thing";\n'
                                'int f(const char *type) { return !strcmp(type, "made.up.event"); }\n')
            write(d, 'tools/apidiff/bound.txt', 'thing.get\nevent:made.up.event\n')
            rc, out = run(d)
            self.assertEqual(rc, 0, out)


if __name__ == '__main__':
    unittest.main()
