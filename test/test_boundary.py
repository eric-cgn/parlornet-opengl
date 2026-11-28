"""The boundaries: the core calls nothing of a platform's but what core/platform.h and core/pn_gl.h declare; only
web/pn_gl.js calls WebGL, and it implements every OpenGL 1.2.1 operation pn_gl.h declares; and the web platform
implements every function platform.h declares."""
import os
import re
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def read(*p):
    with open(os.path.join(ROOT, *p), encoding="utf-8") as f:
        return f.read()


def declared(header, prefix):
    text = re.sub(r"/\*.*?\*/", "", read("core", header), flags=re.S)
    return set(re.findall(r"\b(%s\w+)\s*\(" % prefix, text))


class Boundary(unittest.TestCase):
    def test_the_core_includes_only_its_own_and_the_c_library(self):
        allowed = {"math.h", "stdlib.h", "string.h", "stdio.h", "gl.h"}
        for f in os.listdir(os.path.join(ROOT, "core")):
            for inc in re.findall(r'#include [<"]([^>"]+)[>"]', read("core", f)):
                self.assertTrue(inc in allowed or os.path.exists(os.path.join(ROOT, "core", inc)), (f, inc))

    def test_the_core_uses_little_of_the_c_library(self):
        # no printing, files, time or anything a small system may lack
        for f in os.listdir(os.path.join(ROOT, "core")):
            text = read("core", f)
            for word in ("printf(", "fopen(", "time(", "clock(", "getenv(", "rand("):
                self.assertNotIn(word, text, (f, word))

    def test_only_the_gl_backend_calls_webgl(self):
        webgl = re.compile(r"\b(getContext\(\"webgl|createShader|createProgram|bufferData|vertexAttribPointer|uniform\w*\(|"
                           r"texImage2D|drawElements|drawArrays)")
        for d in ("web",):
            for f in os.listdir(os.path.join(ROOT, d)):
                if f.endswith(".js") and f != "pn_gl.js":
                    self.assertIsNone(webgl.search(read(d, f)), f)
        for f in os.listdir(os.path.join(ROOT, "core")):
            for word in ("getContext", "emscripten", "EM_JS", "EM_ASM"):
                self.assertNotIn(word, read("core", f), (f, word))

    def test_the_gl_backend_implements_the_interface(self):
        ops = declared("pn_gl.h", "gl")
        self.assertGreater(len(ops), 40)
        js = read("web", "pn_gl.js")
        have = set(re.findall(r"^  (gl\w+): function", js, re.M))
        self.assertEqual(ops - have, set())
        self.assertEqual(have - ops, set(), "pn_gl.js implements only the interface")

    def test_the_gl_backend_keeps_the_contract(self):
        js = read("web", "pn_gl.js")
        self.assertEqual(js.count("createProgram("), 1, "one shader emulates the fixed function")
        for word in ("createFramebuffer", "getExtension", "generateMipmap", "drawArraysInstanced", "OES_", "WEBGL_", "readPixels", "FLOAT, w"):
            self.assertNotIn(word, js)
        self.assertIn("isPow2(w) || !PNGL.isPow2(h)", js, "textures are powers of two up to 1024")

    def test_the_web_platform_implements_the_interface(self):
        fns = declared("platform.h", "pf_")
        js = read("web", "pn_web.js")
        have = set(re.findall(r"^  (pf_\w+): function", js, re.M))
        self.assertEqual(fns - have, set())

    def test_the_mac_stub_has_every_function(self):
        fns = declared("platform.h", "pf_")
        stub = read("macos9", "platform_stub.c")
        have = set(re.findall(r"^(?:void|int|double) (pf_\w+)\(", stub, re.M))
        self.assertEqual(fns, have)


if __name__ == "__main__":
    unittest.main()
