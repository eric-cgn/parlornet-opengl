"""Two small things in web/pn_web.js that run under Node with a fake fetch and a fake localStorage: the sign-out request that
clears the cookies is sent again once when it fails, and the Rummy Tile layouts kept before the core listed the recent tables
are cut to eight. Skipped without Node."""
import json
import os
import re
import shutil
import subprocess
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
NODE = shutil.which("node")
SRC = open(os.path.join(ROOT, "web", "pn_web.js"), encoding="utf-8").read()


def piece(start, end):
    i = SRC.index(start)
    return SRC[i:SRC.index(end, i)]


def run(script):
    r = subprocess.run([NODE, "-e", script], capture_output=True, text=True, timeout=30)
    assert r.returncode == 0, r.stderr
    return json.loads(r.stdout)


@unittest.skipUnless(NODE, "no Node")
class StorageJs(unittest.TestCase):
    def forget(self, answers):
        """answers: what each fetch does, 'ok', 'refused' (a 403) or 'fail' (the network). Returns how many were sent."""
        lib = piece("pf_session_forget: function", "\n  },") + "\n  }"
        script = """
          var answers = %s, sent = 0, timers = [];
          global.fetch = function (u, o) {
            sent++;
            var a = answers.shift();
            return a === 'fail' ? Promise.reject(new Error('down')) : Promise.resolve({ok: a === 'ok'});
          };
          global.setTimeout = function (f) { timers.push(f); };
          var lib = ({%s});
          lib.pf_session_forget();
          (function next() {
            setImmediate(function () { if (timers.length) { timers.shift()(); next(); } else console.log(JSON.stringify(sent)); });
          })();
        """ % (json.dumps(answers), lib)
        return run(script)

    def test_sign_out_is_sent_again_once(self):
        self.assertEqual(self.forget(["ok"]), 1)
        self.assertEqual(self.forget(["fail", "ok"]), 2)
        self.assertEqual(self.forget(["refused", "ok"]), 2)
        self.assertEqual(self.forget(["fail", "fail", "ok"]), 2)          # only once more

    def layouts(self, keys):
        fn = piece("trimLayouts: function", "\n    },") + "\n    }"
        script = """
          var store = %s;
          global.localStorage = {
            get length() { return Object.keys(store).length; },
            key: function (i) { return Object.keys(store)[i] || null; },
            getItem: function (k) { return k in store ? store[k] : null; },
            setItem: function (k, v) { store[k] = String(v); },
            removeItem: function (k) { delete store[k]; }
          };
          ({%s}).trimLayouts();
          console.log(JSON.stringify(store));
        """ % (json.dumps(keys), fn)
        return run(script)

    def test_old_layouts_are_cut_to_eight(self):
        keys = {"pn-rtlayout:t%d" % i: "1|0" for i in range(1, 13)}
        keys["pn-sound"] = "on"
        out = self.layouts(keys)
        tables = [k for k in out if k.startswith("pn-rtlayout:")]
        self.assertEqual(len(tables), 8)
        self.assertEqual(out["pn-sound"], "on")
        self.assertEqual(sorted(out["pn-rtlayout.recent"].split(",")), sorted(k.split(":")[1] for k in tables))

    def test_a_list_that_is_there_is_left_alone(self):
        keys = {"pn-rtlayout:t%d" % i: "1|0" for i in range(1, 13)}
        keys["pn-rtlayout.recent"] = "t1"
        self.assertEqual(self.layouts(keys), keys)
        self.assertEqual(self.layouts({"pn-sound": "on"}), {"pn-sound": "on"})
        few = {"pn-rtlayout:t1": "1|0", "pn-rtlayout:t2": "1|0"}
        out = self.layouts(few)
        self.assertEqual(out["pn-rtlayout:t1"], "1|0")
        self.assertEqual(out["pn-rtlayout.recent"], "t1,t2")


if __name__ == "__main__":
    unittest.main()
