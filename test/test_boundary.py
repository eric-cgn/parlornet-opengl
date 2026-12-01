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
        allowed = {"math.h", "stdlib.h", "string.h", "stdarg.h", "gl.h"}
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

    def test_the_stubs_have_every_function(self):
        fns = declared("platform.h", "pf_")
        stub = read("windows", "platform_stub.c")
        have = set(re.findall(r"^(?:void|int|double) (pf_\w+)\(", stub, re.M))
        self.assertEqual(fns, have, "windows")

    def test_the_mac_platform_has_every_function(self):
        fns = declared("platform.h", "pf_")
        src = "".join(read("macos9", f) for f in sorted(os.listdir(os.path.join(ROOT, "macos9"))) if f.endswith(".c"))
        have = set(re.findall(r"^(?:void|int|double) (pf_\w+)\(", src, re.M))
        self.assertEqual(fns - have, set())

    def test_the_mac_platform_passes_on_every_gl_call(self):
        """macos9/gl.c defines each call of core/pn_gl.h and passes it to Apple's OpenGLLibrary."""
        h = re.sub(r"/\*.*?\*/", "", read("core", "pn_gl.h"), flags=re.S)
        calls = set(re.findall(r"^\w[\w ]* \**(gl\w+)\(", h, re.M))
        src = read("macos9", "gl.c")
        have = set(re.findall(r"\b(?:V|R)\((?:\w+, )?(gl\w+),", src))
        self.assertEqual(calls - have, set())


if __name__ == "__main__":
    unittest.main()


# What OpenGL 1.2 and later added, and the extensions' names: none of it may be in the interface or the core.
NEWER = ["GL_CLAMP_TO_EDGE", "GL_CLAMP_TO_BORDER", "GL_BGR", "GL_BGRA", "GL_RESCALE_NORMAL", "GL_LIGHT_MODEL_COLOR_CONTROL",
         "GL_SEPARATE_SPECULAR_COLOR", "GL_SINGLE_COLOR", "GL_TEXTURE_BASE_LEVEL", "GL_TEXTURE_MAX_LEVEL", "GL_TEXTURE_MIN_LOD",
         "GL_TEXTURE_MAX_LOD", "GL_TEXTURE_3D", "GL_UNSIGNED_BYTE_3_3_2", "GL_UNSIGNED_SHORT_4_4_4_4", "GL_UNSIGNED_SHORT_5_6_5",
         "GL_UNSIGNED_INT_8_8_8_8", "GL_MAX_ELEMENTS_VERTICES", "GL_TEXTURE0", "GL_ACTIVE_TEXTURE", "GL_GENERATE_MIPMAP",
         "glDrawRangeElements", "glTexImage3D", "glTexSubImage3D", "glCopyTexSubImage3D", "glActiveTexture",
         "glClientActiveTexture", "glMultiTexCoord", "glBlendColor", "glBlendEquation", "glColorTable", "glConvolutionFilter",
         "glHistogram", "glMinmax", "glSeparableFilter", "glGenBuffers", "glBindBuffer", "glBufferData", "glCreateShader",
         "glUseProgram", "glGenFramebuffers", "glGenerateMipmap", "_ARB", "_EXT", "_APPLE", "_NV", "_ATI", "_SGIS"]


class OpenGL11(unittest.TestCase):
    """The drawing contract is OpenGL 1.1's core, which Windows XP's opengl32.dll exports and Mac OS 9's 1.2.1
    includes."""

    def test_the_interface_is_1_1(self):
        h = read("core", "pn_gl.h")
        for name in NEWER:
            self.assertNotIn(name, re.sub(r"/\*.*?\*/", "", h, flags=re.S), name)

    def test_the_core_uses_only_the_interface(self):
        h = re.sub(r"/\*.*?\*/", "", read("core", "pn_gl.h"), flags=re.S)
        names = set(re.findall(r"\b(GL_\w+)\b", h)) | set(re.findall(r"\b(gl[A-Z]\w*)\s*\(", h))
        for f in os.listdir(os.path.join(ROOT, "core")):
            if not f.endswith(".c"):
                continue
            text = re.sub(r"/\*.*?\*/", "", read("core", f), flags=re.S)
            used = set(re.findall(r"\b(GL_\w+)\b", text)) | set(re.findall(r"\b(gl[A-Z]\w*)\s*\(", text))
            self.assertEqual(used - names, set(), f)
