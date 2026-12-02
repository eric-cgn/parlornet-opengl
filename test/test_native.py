"""The core's own tests, built natively with the system's C compiler as C99 with every warning an error: the
protocol reader, the painter, the drawing, the widgets (through a GL that checks the drawing contract). The Windows and
X11 stubs are built with the core too, so the platform interface stays whole, and the logic of the Mac OS 9 platform is run on its own."""
import os
import shutil
import subprocess
import tempfile
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CC = os.environ.get("CC") or shutil.which("cc") or shutil.which("gcc")
FLAGS = ["-std=c99", "-pedantic", "-Wall", "-Wextra", "-Werror", "-O1"]
CORE = sorted(os.path.join("core", f) for f in os.listdir(os.path.join(ROOT, "core")) if f.endswith(".c"))
TESTGL = ["test/null_gl.c", "test/null_platform.c"]


@unittest.skipUnless(CC, "no C compiler")
class Native(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.mkdtemp()

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.tmp, ignore_errors=True)

    def build_and_run(self, name, sources):
        exe = os.path.join(self.tmp, name)
        r = subprocess.run([CC] + FLAGS + ["-o", exe] + sources + ["-lm"], cwd=ROOT, capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)
        r = subprocess.run([exe], cwd=ROOT, capture_output=True, text=True, timeout=60)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        return r.stdout

    def test_proto(self):
        self.assertIn("ok", self.build_and_run("test_proto", ["test/test_proto.c", "core/pn_proto.c"]))

    def test_paint(self):
        self.assertIn("ok", self.build_and_run("test_paint", ["test/test_paint.c", "core/paint.c"]))

    def test_gfx(self):
        self.assertIn("ok", self.build_and_run("test_gfx", ["test/test_gfx.c", "core/gfx.c", "core/text.c", "core/paint.c", "core/testfont.c", "core/str.c"] + TESTGL))

    def test_ui(self):
        self.assertIn("ok", self.build_and_run("test_ui", ["test/test_ui.c", "core/ui.c", "core/gfx.c", "core/text.c", "core/paint.c", "core/testfont.c", "core/str.c"] + TESTGL))

    def test_app(self):
        sources = [c for c in CORE]
        self.assertIn("ok", self.build_and_run("test_app", ["test/test_app.c"] + sources + TESTGL))

    def test_the_core_is_c89(self):
        """The portable core and the renderer are C89, for the compilers of 25 and 30 years ago (Sun cc, MIPSpro, HP cc,
        MSVC 6): no // comments, no declarations after statements, no long long, no designated initializers, no
        variable-length arrays and no string literals past C89's 509 characters. The platform layers may use more."""
        flags = ["-std=c89", "-pedantic", "-Wall", "-Wextra", "-Werror", "-Wdeclaration-after-statement", "-Woverlength-strings",
                 "-Wvla", "-Wno-unused-parameter", "-fsyntax-only", "-Icore"]
        for src in CORE:
            r = subprocess.run([CC] + flags + [src], cwd=ROOT, capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, "%s: %s" % (src, r.stderr))

    def test_the_x11_stub_links_with_the_core(self):
        self.build_and_run("x11", CORE + ["x11/platform_stub.c", "test/null_gl.c"])

    def test_mac_platform_logic(self):
        """The Mac OS 9 platform's keys, timers, preferences, connection, character set and link opening, with no Toolbox."""
        logic = ["macos9/keys.c", "macos9/timers.c", "macos9/store.c", "macos9/conn.c", "macos9/charset.c", "macos9/shapes.c", "macos9/watch.c",
                 "macos9/evlog.c", "macos9/screen.c", "macos9/openurl.c"]
        self.assertIn("ok", self.build_and_run("test_mac", ["test/test_mac.c"] + logic))

    def test_the_windows_stub_links_with_the_core(self):
        self.build_and_run("windows", CORE + ["windows/platform_stub.c", "test/null_gl.c"])


if __name__ == "__main__":
    unittest.main()
