"""The WebAssembly build (tools/build.sh, in build/web) in headless Chrome: it loads, starts within a few seconds
at a phone's size, draws on its canvas through the OpenGL 1.2.1 emulation, at the screen's own resolution, with no
errors. Skipped without the build or without Chrome."""
import functools
import http.server
import os
import threading
import time
import unittest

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


class Quiet(http.server.SimpleHTTPRequestHandler):
    extensions_map = dict(http.server.SimpleHTTPRequestHandler.extensions_map, **{".wasm": "application/wasm"})

    def log_message(self, *a):
        pass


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


if __name__ == "__main__":
    unittest.main()
