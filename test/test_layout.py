"""The layout of a table at the sizes of phones and of a desktop, in the built page (tools/build.sh, in build/web) in
headless Chrome. The page talks to a parlor of canned answers (fakeserver.py), so each game's table opens with a
board that has the player ann to move. For each game, at each screen size, the test reads the boxes the page says
it laid out (pn_layout) and the pixels it drew, and checks that the board fills the room it was given, that nothing
leaves the screen or lies over anything else, and that the buttons are big enough to press. LAYOUT_SHOTS names a
folder that takes a screenshot of each table, for looking at. Skipped without the build or without Chrome."""
import base64
import functools
import http.server
import os
import threading
import time
import unittest

from browser import Browser, find_chrome
import fakeserver

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WEB = os.path.join(ROOT, "build", "web")
CHROME = find_chrome()
SHOTS = os.environ.get("LAYOUT_SHOTS")

# the sizes in points: three phones upright and turned on their sides, and the windows of a desktop and of Mac OS 9:
# a laptop's window and its full screen, a large screen, and the sizes of older screens
PHONES = [(360, 640), (390, 844), (412, 915), (640, 360), (844, 390), (915, 412)]
DESKTOPS = [(1280, 800), (1920, 1080), (1288, 856), (1440, 900), (1024, 768), (800, 600), (640, 480)]
# how far a part may reach into where the board is drawn: the board's outer frame, which has nothing to press or read
INTRUDE = 18
# At a desktop size the board must reach this share of the canvas's width or of its height, and its drawing must cover
# this share of the canvas. A board with a wide shape reaches the width and one with a square shape reaches the height.
# On a screen that is wider than 1.4 to 1 the board has the whole canvas, so it must come close to the full size.
REACH, REACH_WIDE, AREA = 0.70, 0.85, 0.35
# the smallest window is the exception: Cannon Fire has two sliders and four buttons there, which take the room that the
# board would need
SMALLEST = (640, 480)
REACH_SMALL, AREA_SMALL = 0.55, 0.22

# a position of each game with ann to move, as the server sends a board
STATES = [
    ("backgammon", "backgammon/1", 2, "BRD 24\nP 1 -2 0 0 0 0 5 0 3 0 0 0 -5\nP 13 5 0 0 0 -3 0 -5 0 0 0 0 2\nB 0 0\nO 0 0\nD 6 2\nC 1 -\nW 0\nQ move\nN 2\nDR 6 2\nM 13-11\nM 13-7\nM 24-18\nM 8-6\n"),
    ("backgammon roll", "backgammon/1", 2, "P 1 -2 0 0 0 0 5 0 3 0 0 0 0 -5 0 0 0 -3 0 -5 0 0 0 0 2\nB 0 0\nO 0 0\nC 1 -\nW 0\nQ roll\nCA 1 0\n"),
    ("reversi", "reversi/1", 2, "BRD 8 8\nR 1 01010101\nR 2 10101010\nR 3 01010101\nR 4 10101010\nR 5 01010101\nR 6 10101010\nR 7 01010101\nR 8 1010101.\nC 32 31\nW 0\nS Your move\nM h8\n"),
    ("gridwords", "gridwords/1", 2, "BRD 15 15\nCTR 8 8\nPRM TW 1 1 8 1 15 1 1 8 15 8 1 15 8 15 15 15\nPRM DW 2 2 14 2 3 3 13 3 4 4 12 4 8 8 4 12 12 12 3 13\n"
     "PRM TL 6 2 10 2 8 4 5 5 11 5 2 6 14 6 4 8 12 8 2 10\nPRM DL 4 1 12 1 7 3 9 3 1 4 15 4 6 6 10 6 3 7 7 7\nTIL A 1 9\nTIL E 1 11\nTIL M 3 2\nTIL V 5 2\nTIL D 2 4\n"
     "R AEVMAMD\nK 0 7\nK 1 7\nBAG 86\nT 0 0\nT 1 0\nW 0\nS Your move\n"),
    ("cannonfire", "cannonfire/1", 2, "ARN 72 63\nZ 0 UVSTRNMNLNNNPRUTWWWX\\[]______`_a_^_]\\ZYZZYZYZXZYYYYXWVVVUUUS\nZ 60 SRQPOPQQTTVV\nK 0 17 100\nK 1 49 100\nA 0 45 50\nA 1 135 50\nL 0 4\nL 1 4\nN -3\nW 0\nB 72 0\nT 0 0\nT 1 0\nS Your shot\n"),
    ("rummytile", "rummytile/1", 2, "TIL RBKY 13 2 2\nP 78\nC 14 14\nI 0 0\nG 0 0\nW 0\nH R1 R2 R7 R9 R12 B9 B10 B12 K2 K7 K8 Y1 Y3 Y6\nTP 0 0 none\nS Your turn: play tiles, or end the turn to draw a tile\n"),
    ("rummytile four", "rummytile/1", 4, "TIL RBKY 13 2 2\nP 40\nC 14 11 13 12\nI 1 1 0 1\nG 0 0 0 0\nW 0\nST 1 r R3 R4 R5\nST 2 g R8 B8 K8\nST 3 r B1 B2 B3 B4\nST 4 g Y11 R11 B11\n"
     "H R1 R2 R7 R9 R12 B9 B10 B12 K2 K7 K8 Y1 Y3 Y6\nTP 0 0 none\nS Your turn: play tiles, or end the turn to draw a tile\n"),
]

CRED = """(function (n, p) {
  var f = document.querySelector('form.pn-cred');
  if (!f) return 0;
  var u = f.querySelector('input[name=username]'), s = f.querySelector('input[type=password]');
  if (n !== null) u.value = n;
  if (p !== null) s.value = p;
  f.requestSubmit();
  return 1;
})(%s, %s)"""
LAYOUT = "(function(){var p=Module._malloc(12000);Module._pn_layout(p,12000);var s=Module.UTF8ToString(p);Module._free(p);return s})()"
# the box that holds what the page drew in a rectangle: every pixel that is not one of the backgrounds counts
CONTENT = """(function (rx, ry, rw, rh) {
  var cv = document.getElementById('pn'), c = document.createElement('canvas');
  c.width = cv.width; c.height = cv.height;
  var x = c.getContext('2d'); x.drawImage(cv, 0, 0);
  var d = x.getImageData(0, 0, c.width, c.height).data, x0 = 1e9, y0 = 1e9, x1 = -1, y1 = -1;
  var bgs = [[0x14, 0x17, 0x1b], [0x12, 0x15, 0x19], [0x0e, 0x16, 0x20], [0x0b, 0x12, 0x1a]];
  for (var j = Math.max(0, ry | 0); j < Math.min(c.height, (ry + rh) | 0); j++) for (var i = Math.max(0, rx | 0); i < Math.min(c.width, (rx + rw) | 0); i++) {
    var k = (j * c.width + i) * 4, far = true;
    for (var b = 0; b < bgs.length && far; b++) if (Math.abs(d[k] - bgs[b][0]) + Math.abs(d[k + 1] - bgs[b][1]) + Math.abs(d[k + 2] - bgs[b][2]) <= 40) far = false;
    if (far) { if (i < x0) x0 = i; if (i > x1) x1 = i; if (j < y0) y0 = j; if (j > y1) y1 = j; }
  }
  return [x0, y0, x1, y1];
})(%s, %s, %s, %s)"""

# every width the page measures for its text is a tenth more
WIDER = """(function () {
  var m = CanvasRenderingContext2D.prototype.measureText;
  CanvasRenderingContext2D.prototype.measureText = function (t) {
    var r = m.call(this, t), w = r.width * 1.1;
    return new Proxy(r, {get: function (o, k) { return k === 'width' ? w : (typeof o[k] === 'function' ? o[k].bind(o) : o[k]); }});
  };
})();"""

# for each row of a rectangle, how many pixels in the middle of it are a tile's light face
FACE = """(function (rx, ry, rw, rh) {
  var cv = document.getElementById('pn'), c = document.createElement('canvas');
  c.width = cv.width; c.height = cv.height;
  var x = c.getContext('2d'); x.drawImage(cv, 0, 0);
  var d = x.getImageData(0, 0, c.width, c.height).data, rows = [];
  for (var j = ry | 0; j < ry + rh; j++) {
    var n = 0;
    for (var i = (rx + rw / 2 - 40) | 0; i < rx + rw / 2 + 40; i++) {
      var k = (j * c.width + i) * 4;
      if (d[k] > 200 && d[k + 1] > 200 && d[k + 2] > 190) n++;
    }
    rows.push(n);
  }
  return rows;
})(%s, %s, %s, %s)"""

# a button this small is meant to be quiet (Backgammon's Offer to resign)
SMALL = {"Offer to resign"}


class Quiet(http.server.SimpleHTTPRequestHandler):
    extensions_map = dict(http.server.SimpleHTTPRequestHandler.extensions_map, **{".wasm": "application/wasm"})

    def log_message(self, *a):
        pass


def parse(text):
    """The page's report: its mode, the named boxes, and the widgets."""
    mode, boxes, widgets = "", [], []
    for line in text.strip().split("\n"):
        f = line.split(" ", 5)
        if f[0] == "layout":
            mode = f[1]
        elif f[0] == "outline":
            pass
        elif f[0] in ("b", "s", "g"):
            widgets.append((f[0], tuple(int(v) for v in f[1:5]), f[5] if len(f) > 5 else ""))
        else:
            boxes.append((f[0], tuple(int(v) for v in f[1:5])))
    return mode, boxes, widgets


def outline_of(text):
    """Where the board is drawn, as the page says: its four corners from the top left round to the bottom left."""
    for line in text.split("\n"):
        if line.startswith("outline "):
            v = [int(n) for n in line.split()[1:]]
            return list(zip(v[0::2], v[1::2]))
    raise AssertionError("the page gave no outline of the board")


def intrusion(o, box):
    """How far a box at the left or the right of the canvas reaches into the outline's left or right edge."""
    x, y, w, h = box
    (tlx, tly), (trx, try_), (brx, bry), (blx, bly) = o
    ya, yb = max(y, tly), min(y + h, bly)
    if ya >= yb:
        return 0
    if x + w / 2 < (tlx + trx) / 2:
        edge = lambda yy: tlx + (blx - tlx) * (yy - tly) / (bly - tly)
        return max(x + w - edge(ya), x + w - edge(yb))
    edge = lambda yy: trx + (brx - trx) * (yy - try_) / (bry - try_)
    return max(edge(ya) - x, edge(yb) - x)


def overlap(a, b):
    """Whether two boxes (x, y, w, h) share more than a pixel's edge."""
    return a[0] + 1 < b[0] + b[2] and b[0] + 1 < a[0] + a[2] and a[1] + 1 < b[1] + b[3] and b[1] + 1 < a[1] + a[3]


def inside(a, b):
    """Whether box a lies inside box b."""
    return a[0] >= b[0] - 1 and a[1] >= b[1] - 1 and a[0] + a[2] <= b[0] + b[2] + 1 and a[1] + a[3] <= b[1] + b[3] + 1


@unittest.skipUnless(os.path.exists(os.path.join(WEB, "play.wasm")), "no build (tools/build.sh)")
@unittest.skipUnless(CHROME, "no Chrome or Chromium")
class Layout(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.httpd = http.server.ThreadingHTTPServer(("127.0.0.1", 0), functools.partial(Quiet, directory=WEB))
        threading.Thread(target=cls.httpd.serve_forever, daemon=True).start()
        cls.url = "http://127.0.0.1:%d/index.html" % cls.httpd.server_address[1]
        cls.b = Browser(CHROME)
        if SHOTS:
            os.makedirs(SHOTS, exist_ok=True)

    @classmethod
    def tearDownClass(cls):
        cls.b.close()
        cls.httpd.shutdown()

    def open_table(self, key, seats, body, detail=None):
        b = self.b
        ident = fakeserver.install(b, key, body, seats)
        # a countdown that changes the status line is not what these tests measure
        b.call("Page.addScriptToEvaluateOnNewDocument", source="try { localStorage.setItem('pn-autoturn', 'off'); } catch (e) {}")
        b.size(390, 844, scale=1, mobile=True)
        b.open(self.url + ("?detail=" + detail if detail else ""))
        self.assertTrue(b.wait("typeof Module !== 'undefined' && !!Module._pn_layout && document.getElementById('pn').width > 0"))
        self.assertTrue(b.wait(CRED % ('"ann"', 'null'), 10), "no sign-in form")
        time.sleep(0.5)
        self.assertTrue(b.wait(CRED % ('null', '"Swordfish 1997"'), 10))
        self.assertTrue(b.wait("(document.getElementById('pn').getAttribute('aria-label') || '').indexOf('lobby') >= 0", 10), "no lobby")
        b.js("location.hash = '#/table/7'; true")
        self.assertTrue(b.wait("(document.getElementById('pn').getAttribute('aria-label') || '').indexOf('table 7') >= 0", 10), "no table")
        fakeserver.remove(b, ident)

    def settle(self, w, h):
        """The page's layout once the size is taken and the board has had its frames, as its report says."""
        b = self.b
        self.assertTrue(b.wait("document.getElementById('pn').width === %d" % w, 10), "the canvas did not take the size")
        last = None
        end = time.time() + 10
        while time.time() < end:
            time.sleep(0.25)
            now = b.js(LAYOUT)
            if now == last and "\ng " in now:
                return now
            prev, last = last, now
        self.fail("the layout did not settle at %dx%d:\n%s\n--\n%s" % (w, h, prev, last))

    def check(self, name, w, h, text):
        mode, boxes, widgets = parse(text)
        where = "%s at %dx%d (%s)" % (name, w, h, mode)
        board = dict(boxes)["board"]
        canvas = (0, 0, w, h)
        parts = [(n, r) for n, r in boxes if n != "board"]
        # everything is on the screen
        for n, r in boxes:
            self.assertTrue(inside(r, canvas), "%s: %s %s is off the screen" % (where, n, r))
        for kind, r, label in widgets:
            if kind != "g":
                self.assertTrue(inside(r, canvas), "%s: %r %s is off the screen" % (where, label, r))
        # the buttons are big enough to press, and the sliders are
        for kind, r, label in widgets:
            if kind == "b" and "board" not in label and r[2] < 44 and label not in ("ann", "bot", "bot1", "bot2"):
                self.fail("%s: button %r is %d points wide" % (where, label, r[2]))
            if kind == "b" and r[2] >= 44:
                self.assertGreaterEqual(r[3], 30 if label in SMALL else 44, "%s: button %r is %d points high" % (where, label, r[3]))
            if kind == "s":
                self.assertGreaterEqual(r[3], 36, "%s: slider %r is %d points high" % (where, label, r[3]))
                self.assertGreaterEqual(r[2], 120, "%s: slider %r is %d points wide" % (where, label, r[2]))
        # nothing lies over anything else, except a part that holds another
        boxed = [(n, r) for n, r in parts] + [("button " + label, r) for kind, r, label in widgets if kind in ("b", "s")]
        for i, (n1, r1) in enumerate(boxed):
            for n2, r2 in boxed[i + 1:]:
                if overlap(r1, r2) and not inside(r1, r2) and not inside(r2, r1):
                    self.fail("%s: %s %s lies over %s %s" % (where, n1, r1, n2, r2))
        if mode != "corners":
            for n, r in boxed:
                if n != "pill" and not n.startswith("button Zoom") and not n.startswith("button Show the whole") and overlap(r, board):
                    self.fail("%s: %s %s lies over the board %s" % (where, n, r, board))
        # the board has most of the room, and what it draws fills the room it was given on one side at least
        self.assertGreaterEqual(board[2] * board[3], 0.28 * w * h, "%s: the board %s is small" % (where, board))
        x0, y0, x1, y1 = self.b.js(CONTENT % board)
        self.assertGreater(x1, x0, "%s: nothing is drawn on the board" % where)
        fw, fh = (x1 - x0 + 1) / board[2], (y1 - y0 + 1) / board[3]
        self.assertTrue(fw >= 0.85 or fh >= 0.85, "%s: the board's drawing takes %.0f%% by %.0f%% of its room %s" % (where, fw * 100, fh * 100, board))
        return mode, board

    def check_reach(self, name, w, h, text, mode, game_fills):
        """At a desktop size the board is as large as the room allows, and the parts in the corners stay off its drawing."""
        o = outline_of(text)
        xs, ys = [p[0] for p in o], [p[1] for p in o]
        fw, fh = (max(xs) - min(xs)) / w, (max(ys) - min(ys)) / h
        where = "%s at %dx%d (%s)" % (name, w, h, mode)
        self.assertGreaterEqual(min(xs), -1, "%s: the board's drawing leaves the screen" % where)
        self.assertGreaterEqual(min(ys), -1, "%s: the board's drawing leaves the screen" % where)
        self.assertLessEqual(max(xs), w + 1, "%s: the board's drawing leaves the screen" % where)
        self.assertLessEqual(max(ys), h + 1, "%s: the board's drawing leaves the screen" % where)
        need, area = (REACH_SMALL, AREA_SMALL) if (w, h) == SMALLEST else (REACH_WIDE if w >= 1.4 * h else REACH, AREA)
        self.assertGreaterEqual(max(fw, fh), need, "%s: the board's drawing reaches %.0f%% of the width and %.0f%% of the height" % (where, fw * 100, fh * 100))
        self.assertGreaterEqual(fw * fh, area, "%s: the board's drawing covers %.0f%% of the screen" % (where, fw * fh * 100))
        if mode == "corners" and not game_fills:
            mode_, boxes, widgets = parse(text)
            for n, r in boxes:
                if n not in ("board", "pill"):
                    self.assertLessEqual(intrusion(o, r), INTRUDE, "%s: %s %s lies over the board's drawing %s" % (where, n, r, o))
            for kind, r, label in widgets:
                if kind in ("b", "s") and not label.startswith(("Zoom", "Show the whole")):
                    self.assertLessEqual(intrusion(o, r), INTRUDE, "%s: %r %s lies over the board's drawing %s" % (where, label, r, o))

    def walk(self, sizes, tag=""):
        """Every state at every size: the checks, and where the layout went."""
        b = self.b
        seen = {}
        for name, key, seats, body in STATES:
            self.open_table(key, seats, body)
            for mobile, group in sizes:
                for w, h in group:
                    with self.subTest(game=name + tag, size="%dx%d" % (w, h)):
                        b.size(w, h, scale=1, mobile=mobile)
                        text = self.settle(w, h)
                        if SHOTS:
                            b.screenshot(os.path.join(SHOTS, "%s%s-%dx%d.png" % (name.replace(" ", "-"), tag, w, h)))
                        seen[(name, w, h)] = self.check(name, w, h, text)
                        if (w, h) in DESKTOPS:
                            self.check_reach(name, w, h, text, seen[(name, w, h)][0], name.startswith("rummytile"))
            self.assertEqual(b.errors, [])
        return seen

    def test_every_game_at_every_size(self):
        seen = self.walk(((True, PHONES), (False, DESKTOPS)))
        # a phone held upright puts the actions under the board, and a phone on its side puts them beside it
        for name, key, seats, body in STATES:
            for w, h in ((390, 844), (412, 915)):
                self.assertEqual(seen[(name, w, h)][0], "strips", "%s at %dx%d" % (name, w, h))
        for name in ("cannonfire", "rummytile", "rummytile four", "gridwords"):
            for w, h in ((640, 360), (844, 390), (915, 412)):
                self.assertIn(seen[(name, w, h)][0], ("sides", "corners"), "%s at %dx%d" % (name, w, h))

    def test_the_layout_is_the_same_at_every_graphics_detail(self):
        """The graphics detail changes how the board is drawn and nothing else: the boxes of the table, the buttons and the
        outline of the board are the same at the lowest, the high and the highest detail, at a phone's size and at the
        sizes of a window."""
        sizes = ((True, [(390, 844), (844, 390)]), (False, [(1288, 856), (1024, 768), (1440, 900)]))
        for name, key, seats, body in STATES:
            texts = {}
            for detail in ("low", "high", "extreme"):
                self.open_table(key, seats, body, detail)
                for mobile, group in sizes:
                    for w, h in group:
                        self.b.size(w, h, scale=1, mobile=mobile)
                        texts[(detail, w, h)] = self.settle(w, h)
            for (detail, w, h), text in texts.items():
                with self.subTest(game=name, size="%dx%d" % (w, h), detail=detail):
                    self.assertEqual(text, texts[("low", w, h)], "%s at %dx%d is laid out differently at the %s detail" % (name, w, h, detail))

    def tap(self, x, y):
        for kind in ("mousePressed", "mouseReleased"):
            self.b.call("Input.dispatchMouseEvent", type=kind, x=x, y=y, button="left", clickCount=1)
            time.sleep(0.05)

    def test_the_main_button_of_each_game_can_be_pressed(self):
        """At the phone sizes the page's own box for a button is where a tap on it reaches the game. The table
        sends the move to the parlor, and the page keeps what it sent."""
        b = self.b
        for name, label in (("backgammon roll", "Roll"), ("cannonfire", "Fire"), ("rummytile", "Draw")):
            state = [s for s in STATES if s[0] == name][0]
            self.open_table(state[1], state[2], state[3])
            for w, h in PHONES:
                with self.subTest(game=name, size="%dx%d" % (w, h)):
                    b.size(w, h, scale=1, mobile=True)
                    text = self.settle(w, h)
                    boxes = [r for kind, r, text_label in parse(text)[2] if kind == "b" and text_label == label]
                    self.assertEqual(len(boxes), 1, "no %s button" % label)
                    x, y, bw, bh = boxes[0]
                    before = len([l for l in b.js("window.__sent") if l.startswith(("MOVE\t", "END\t"))])
                    self.tap(x + bw / 2, y + bh / 2)
                    self.assertTrue(b.wait("window.__sent.filter(function (l) { return /^(MOVE|END)\\t/.test(l); }).length > %d" % before, 5),
                                    "%s sent nothing to the parlor" % label)
                    time.sleep(0.5)
            self.assertEqual(b.errors, [])

    def test_the_grid_words_rack_is_big_enough_to_pick_on_a_tall_screen(self):
        """On a phone held upright the tiles of the rack are larger than the board's squares, so a finger can pick one.
        The test measures the light face of the tile in the middle of the rack, in rows of the screen."""
        state = [s for s in STATES if s[0] == "gridwords"][0]
        self.open_table(state[1], state[2], state[3])
        for w, h in ((360, 640), (390, 844), (412, 915)):
            with self.subTest(size="%dx%d" % (w, h)):
                self.b.size(w, h, scale=1, mobile=True)
                board = dict(parse(self.settle(w, h))[1])["board"]
                rows = self.b.js(FACE % (board[0], board[1] + board[3] * 0.75, board[2], board[3] * 0.25))
                run = best = 0
                for n in rows:
                    run = run + 1 if n > 8 else 0
                    best = max(best, run)
                self.assertGreaterEqual(best, 0.05 * w, "the rack's tiles are %d points high" % best)

    def test_with_wider_text(self):
        """Another computer's fonts may be wider than the ones the layout was drawn with. Text a tenth wider must not
        push a board off the phone's screen."""
        self.b.call("Page.addScriptToEvaluateOnNewDocument", source=WIDER)
        self.walk(((True, [(360, 640), (640, 360), (844, 390)]),), " wider")


if __name__ == "__main__":
    unittest.main()
