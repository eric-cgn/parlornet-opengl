"""The WebAssembly build (tools/build.sh, in build/web) in headless Chrome: it loads, starts within a few seconds
at a phone's size, draws on its canvas at the screen's own resolution with no errors; its WebGL calls keep the
OpenGL 1.1 contract; and its fixed scenes match the pixel references in test/ref, which every platform's drawing
must match. Skipped without the build or without Chrome. UPDATE_REFS=1 writes the references anew."""
import functools
import http.server
import os
import threading
import time
import base64
import unittest

import png
from browser import Browser, find_chrome

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WEB = os.path.join(ROOT, "build", "web")
CHROME = find_chrome()

# how much of the canvas is not the background, from a copy of it on a 2D canvas (the page's WebGL keeps its
# drawing buffer)
DRAWN = """(function () {
  var cv = document.getElementById('pn'), c = document.createElement('canvas');
  c.width = cv.width; c.height = cv.height;
  var x = c.getContext('2d'); x.drawImage(cv, 0, 0);
  var d = x.getImageData(0, 0, c.width, c.height).data, n = 0;
  for (var i = 0; i < d.length; i += 4) if (Math.abs(d[i] - 0x14) + Math.abs(d[i + 1] - 0x17) + Math.abs(d[i + 2] - 0x1b) > 30) n++;
  return n / (d.length / 4);
})()"""


# the canvas's pixels, RGBA, rows from the top
PIXELS = """(function () {
  var cv = document.getElementById('pn'), c = document.createElement('canvas');
  c.width = cv.width; c.height = cv.height;
  var x = c.getContext('2d'); x.drawImage(cv, 0, 0);
  var d = x.getImageData(0, 0, c.width, c.height).data, s = '';
  for (var i = 0; i < d.length; i += 32768) s += String.fromCharCode.apply(null, d.subarray(i, i + 32768));
  return [c.width, c.height, btoa(s)];
})()"""

# Before the page runs: every call it makes on a WebGL context is counted, and each texture's size kept.
RECORD = """(function () {
  window.__gl = {calls: {}, textures: []};
  var P = WebGLRenderingContext.prototype;
  Object.getOwnPropertyNames(P).forEach(function (k) {
    var d = Object.getOwnPropertyDescriptor(P, k);
    if (!d || typeof d.value !== 'function') return;
    var f = d.value;
    P[k] = function () {
      window.__gl.calls[k] = (window.__gl.calls[k] || 0) + 1;
      if (k === 'texImage2D' && arguments.length === 9) window.__gl.textures.push([arguments[3], arguments[4]]);
      return f.apply(this, arguments);
    };
  });
})();"""
# the WebGL calls an emulation of OpenGL 1.1's fixed function needs, and no more
ALLOWED = {"activeTexture", "attachShader", "bindBuffer", "bindTexture", "blendFunc", "bufferData", "clear", "clearColor",
           "colorMask", "compileShader", "createBuffer", "createProgram", "createShader", "createTexture", "cullFace",
           "deleteTexture", "depthFunc", "depthMask", "disable", "disableVertexAttribArray", "drawArrays", "drawElements",
           "enable", "enableVertexAttribArray", "flush", "getAttribLocation", "getProgramParameter", "getShaderParameter",
           "getUniformLocation", "linkProgram", "pixelStorei", "scissor", "shaderSource", "texImage2D", "texParameteri",
           "texSubImage2D", "uniform1f", "uniform1i", "uniform3f", "uniform3fv", "uniformMatrix3fv", "uniformMatrix4fv",
           "useProgram", "vertexAttrib2f", "vertexAttrib3f", "vertexAttrib4f", "vertexAttribPointer", "viewport",
           "getShaderInfoLog", "getProgramInfoLog", "getParameter", "getError"}
REF = os.path.join(ROOT, "test", "ref")


class Quiet(http.server.SimpleHTTPRequestHandler):
    extensions_map = dict(http.server.SimpleHTTPRequestHandler.extensions_map, **{".wasm": "application/wasm"})

    def log_message(self, *a):
        pass

    def do_GET(self):
        # /classic.html is the page as a parlor with a web site serves it: with that site's address in the meta tag
        if self.path.split("?")[0] == "/classic.html":
            with open(os.path.join(WEB, "index.html"), "rb") as f:
                body = f.read().replace(b'<meta name="pn-classic" content="">', b'<meta name="pn-classic" content="https://games.example.org/">')
            self.send_response(200)
            self.send_header("Content-Type", "text/html")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
        else:
            super().do_GET()


@unittest.skipUnless(os.path.exists(os.path.join(WEB, "play.wasm")), "no build (tools/build.sh)")
@unittest.skipUnless(CHROME, "no Chrome or Chromium")
class Web(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.httpd = http.server.ThreadingHTTPServer(("127.0.0.1", 0), functools.partial(Quiet, directory=WEB))
        threading.Thread(target=cls.httpd.serve_forever, daemon=True).start()
        cls.url = "http://127.0.0.1:%d/index.html" % cls.httpd.server_address[1]
        cls.b = Browser(CHROME)

    @classmethod
    def tearDownClass(cls):
        cls.b.close()
        cls.httpd.shutdown()

    def test_loads_and_draws(self):
        b = self.b
        b.size(390, 844, scale=3, mobile=True)
        t0 = time.time()
        b.open(self.url)
        self.assertTrue(b.wait("typeof _pn_frame === 'function' && document.getElementById('pn').width > 0"))
        started = time.time() - t0
        self.assertLess(started, 5, "it starts within five seconds")
        self.assertTrue(b.wait("(%s) > 0.02" % DRAWN, 10), "something is drawn")
        self.assertTrue(b.wait("document.getElementById('pn').width === 390 * 3"), "at the screen's own resolution")
        self.assertFalse(b.js("document.getElementById('pn-nogl').hidden === false"))
        self.assertEqual(b.errors, [])

    def test_full_screen_follows_what_the_browser_can_do(self):
        """The page goes full screen where the Fullscreen API is (with its webkit prefix), says to use the Home Screen
        on an iPhone, which has none for a page, and has no button and no note in an installed web app."""
        b = self.b
        b.size(390, 844, scale=1, mobile=True)
        b.open(self.url)
        self.assertTrue(b.wait("typeof PNW !== 'undefined' && typeof _pn_frame === 'function'"))
        info = "JSON.stringify(PNW.fsInfo())"
        self.assertEqual(b.js("PNW.fsInfo().api"), True)                       # Chrome has it
        b.js("Object.defineProperty(document, 'fullscreenEnabled', {value: false, configurable: true});"
             "Object.defineProperty(document, 'webkitFullscreenEnabled', {value: false, configurable: true});"
             "Object.defineProperty(navigator, 'userAgent', {value: 'Mozilla/5.0 (iPhone; CPU iPhone OS 17_5 like Mac OS X) Safari/604.1', configurable: true}); true")
        self.assertEqual(b.js("PNW.fsInfo().api"), False)
        self.assertEqual(b.js("PNW.fsInfo().note"), True)                      # an iPhone in Safari: add it to the Home Screen
        b.js("Object.defineProperty(navigator, 'standalone', {value: true, configurable: true}); true")
        self.assertEqual(b.js("PNW.fsInfo().note"), False)                     # installed: no browser bars to hide
        b.js("Object.defineProperty(navigator, 'standalone', {value: false, configurable: true});"
             "Object.defineProperty(document, 'webkitFullscreenEnabled', {value: true, configurable: true});"
             "document.documentElement.webkitRequestFullscreen = function () {}; true")
        self.assertEqual(b.js("PNW.fsInfo().api"), True)                       # an iPad: the prefixed API
        self.assertEqual(b.js("PNW.fsInfo().note"), False)

    # the elements the keyboard reaches, in the order it reaches them
    TABBABLE = """Array.prototype.filter.call(document.querySelectorAll('a[href], button, input, select, textarea, [tabindex]'),
      function (e) { return e.tabIndex >= 0 && !e.hidden && !e.closest('[hidden]'); }).map(function (e) { return e.id; })"""

    def test_the_plain_pages_link_comes_first(self):
        """Play is not offered as accessible: the plain web pages are. The first thing the keyboard reaches is a link to
        them, which shows only while it has the focus, and the canvas's name points there too."""
        b = self.b
        b.size(390, 844, scale=3, mobile=True)
        b.open(self.url)
        self.assertTrue(b.wait("typeof _pn_frame === 'function' && document.getElementById('pn').width > 0"))
        order = b.js(self.TABBABLE)
        self.assertEqual(order[:2], ["pn-skip", "pn"])
        link = "document.getElementById('pn-skip')"
        self.assertEqual(b.js(link + ".textContent"), "Using a screen reader? The plain web pages are the accessible version.")
        self.assertEqual(b.js(link + ".getAttribute('href')"), "/welcome.htm", "no parlor address: this host's welcome page")
        self.assertTrue(b.js(link + ".href.endsWith('/welcome.htm')"))
        self.assertLess(b.js(link + ".getBoundingClientRect().right"), 0, "off the screen until it has the focus")
        b.call("Emulation.setFocusEmulationEnabled", enabled=True)    # the page counts as focused, so :focus applies
        b.js(link + ".focus(); true")
        self.assertEqual(b.js("document.activeElement.id"), "pn-skip")
        self.assertGreaterEqual(b.js(link + ".getBoundingClientRect().left"), 0, "on the screen with the focus")
        self.assertIn("The plain web pages are the accessible version.", b.js("document.getElementById('pn').getAttribute('aria-label')"))
        self.assertEqual(b.errors, [])

    def test_the_plain_pages_link_goes_to_the_parlors_address(self):
        b = self.b
        b.size(390, 844, scale=3, mobile=True)
        b.open(self.url.replace("/index.html", "/classic.html"))
        self.assertTrue(b.wait("typeof _pn_frame === 'function' && document.getElementById('pn').width > 0"))
        self.assertEqual(b.js("document.getElementById('pn-skip').href"), "https://games.example.org/welcome.htm")

    def scene(self, n):
        b = self.b
        b.size(800, 500, scale=1)
        b.open(self.url)
        self.assertTrue(b.wait("typeof Module !== 'undefined' && !!Module._pn_test_scene && document.getElementById('pn').width === 800"))
        b.js("Module._pn_test_scene(%d); true" % n)
        time.sleep(0.5)
        w, h, data = b.js(PIXELS)
        return w, h, base64.b64decode(data)

    def test_pixel_references(self):
        """The fixed scenes, drawn with the bitmap face, against test/ref/scene-N.png. A pixel counts as different
        when a channel is off by more than 24 (the edges a GPU antialiases its own way), and at most 0.5% may be."""
        for n in (1, 2):
            w, h, px = self.scene(n)
            path = os.path.join(REF, "scene-%d.png" % n)
            if os.environ.get("UPDATE_REFS"):
                os.makedirs(REF, exist_ok=True)
                png.write(path, w, h, px)
                continue
            rw, rh, ref = png.read(path)
            self.assertEqual((w, h), (rw, rh))
            off = sum(1 for i in range(0, len(px), 4) if max(abs(px[i + k] - ref[i + k]) for k in range(3)) > 24)
            self.assertLess(off / (w * h), 0.005, "scene %d: %d pixels differ" % (n, off))

    def stats_px(self):
        """The pixels the last frame filled, from the program's own counters."""
        line = self.b.js("(function(){var p=Module._malloc(400);Module._pn_stats(p,400);var s=Module.UTF8ToString(p);Module._free(p);return s})()")
        return int(line.split("fill ")[1].split(" px")[0])

    def test_low_detail_redraws_only_what_changed(self):
        """At the lowest detail, on a platform that keeps the picture from one frame to the next, a frame draws only the
        part of the screen that is not what it was, and the picture is the one a whole redraw gives. The scenes 3 to 5
        are a screen with a square that moves, and 6 to 8 a board with a piece that moves."""
        b = self.b
        runs = {}
        for keep in ("1", "0"):
            b.size(800, 500, scale=1)
            b.open(self.url + "?detail=low&keep=" + keep)
            self.assertTrue(b.wait("typeof Module !== 'undefined' && !!Module._pn_test_scene && document.getElementById('pn').width === 800"))
            rows = {}
            for n in (3, 4, 5, 6, 7, 8):
                b.js("Module._pn_test_scene(%d); true" % n)
                time.sleep(0.5)
                w, h, data = b.js(PIXELS)
                rows[n] = (base64.b64decode(data), self.stats_px())
            runs[keep] = rows
        for n in (3, 4, 5, 6, 7, 8):
            a, c = runs["1"][n][0], runs["0"][n][0]
            off = sum(1 for i in range(0, len(a), 4) if max(abs(a[i + k] - c[i + k]) for k in range(3)) > 8)
            self.assertLess(off / (800 * 500), 0.001, "scene %d: %d pixels differ from a whole redraw" % (n, off))
        for n in (4, 5, 7, 8):
            self.assertLess(runs["1"][n][1], runs["0"][n][1] / 4, "scene %d draws a part, not the whole" % n)
        self.assertEqual(b.errors, [])

    def test_webgl_calls_keep_the_contract(self):
        b = self.b
        b.call("Page.addScriptToEvaluateOnNewDocument", source=RECORD)
        for n in (1, 2):
            self.scene(n)
        gl = b.js("window.__gl")
        self.assertEqual(set(gl["calls"]) - ALLOWED, set())
        self.assertEqual(gl["calls"].get("createProgram"), 1, "one shader")
        self.assertTrue(gl["textures"])
        for w, h in gl["textures"]:
            self.assertTrue(w <= 1024 and h <= 1024 and not w & (w - 1) and not h & (h - 1), (w, h))


if __name__ == "__main__":
    unittest.main()
