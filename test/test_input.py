"""The pointer's shapes and the way pieces are moved, in the built page (tools/build.sh, in build/web) in headless Chrome.
The page talks to a parlor of canned answers (fakeserver.py), so each game's table opens with a board that has the
player ann to move. The tests move a mouse and tap a touch screen over the page's canvas and read the shape the page
gives the canvas as its CSS cursor. The core says where the movable things are (pn_spots), in points. Skipped without
the build or without Chrome."""
import functools
import http.server
import json
import os
import threading
import time
import unittest

from browser import Browser, find_chrome
import fakeserver

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WEB = os.path.join(ROOT, "build", "web")
CHROME = find_chrome()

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
SPOTS = "(function(){var p=Module._malloc(16000);Module._pn_spots(p,16000);var s=Module.UTF8ToString(p);Module._free(p);return s})()"
CURSOR = "getComputedStyle(document.getElementById('pn')).cursor"
# the colors of the canvas at some points, read back from the page
PIXELS = """(function (pts) {
  var cv = document.getElementById('pn'), c = document.createElement('canvas');
  c.width = cv.width; c.height = cv.height;
  var x = c.getContext('2d'); x.drawImage(cv, 0, 0);
  return pts.map(function (p) { var d = x.getImageData(p[0], p[1], 1, 1).data; return [d[0], d[1], d[2]]; });
})(%s)"""
DETAILS = ("low", "high")
SENT = "window.__sent.filter(function (l) { return /^(MOVE|END)\\t/.test(l); })"

GRIDWORDS = ("gridwords/1", 2, "BRD 15 15\nCTR 8 8\nPRM TW 1 1 8 1 15 1 1 8 15 8 1 15 8 15 15 15\nPRM DW 2 2 14 2 3 3 13 3 4 4 12 4 8 8 4 12 12 12 3 13\n"
             "PRM TL 6 2 10 2 8 4 5 5 11 5 2 6 14 6 4 8 12 8 2 10\nPRM DL 4 1 12 1 7 3 9 3 1 4 15 4 6 6 10 6 3 7 7 7\nTIL A 1 9\nTIL E 1 11\nTIL M 3 2\nTIL V 5 2\nTIL D 2 4\n"
             "R AEVMAMD\nK 0 7\nK 1 7\nBAG 86\nT 0 0\nT 1 0\nW 0\nS Your move\n")
REVERSI = ("reversi/1", 2, "BRD 8 8\nR 1 01010101\nR 2 10101010\nR 3 01010101\nR 4 10101010\nR 5 01010101\nR 6 10101010\nR 7 01010101\nR 8 1010101.\nC 32 31\nW 0\nS Your move\nM h8\n")
CANNON = ("cannonfire/1", 2, "ARN 72 63\nZ 0 UVSTRNMNLNNNPRUTWWWX\\[]______`_a_^_]\\ZYZZYZYZXZYYYYXWVVVUUUS\nZ 60 SRQPOPQQTTVV\nK 0 17 100\nK 1 49 100\nA 0 45 50\nA 1 135 50\nL 0 4\nL 1 4\nN -3\nW 0\nB 72 0\nT 0 0\nT 1 0\nS Your shot\n")
BACKGAMMON = ("backgammon/1", 2, "P 1 -2 0 0 0 0 5 0 3 0 0 0 -5\nP 13 5 0 0 0 -3 0 -5 0 0 0 0 2\nB 0 0\nO 0 0\nD 6 1\nC 1 -\nW 0\nQ move\nN 2\nDR 6 1\n"
              "M 13-7\nM 24-18\nM 24-23\nM 8-2\nM 8-7\nM 6-5\nS Your move\n")
BACKGAMMON_FULL = ("backgammon/1", 2, "P 1 -2 0 0 0 0 7 0 3 0 0 0 -5\nP 13 5 0 0 0 -3 0 -5 0 0 0 0 1\nB 1 1\nO 2 3\nD 6 1\nC 1 -\nW 0\nQ move\nN 2\nDR 6 1\n"
                   "M bar-19\nM 13-7\nS Your move\n")
BACKGAMMON_ROLL = ("backgammon/1", 2, "P 1 -2 0 0 0 0 5 0 3 0 0 0 -5\nP 13 5 0 0 0 -3 0 -5 0 0 0 0 2\nB 0 0\nO 0 0\nC 1 -\nW 0\nQ roll\nCA 1 0\nS Your turn: roll or double\n")
BACKGAMMON_END = ("backgammon/1", 2, "P 1 -2 0 0 0 0 5 0 3 0 0 0 -5\nP 13 5 0 0 0 -3 0 -5 0 0 0 0 2\nB 0 0\nO 0 0\nD\nC 1 -\nW 0\nQ move\nN 0\nDR 6 1\nS Turn complete\n")
RUMMY = ("rummytile/1", 2, "TIL RBKY 13 2 2\nP 78\nC 14 14\nI 0 0\nG 0 0\nW 0\nH R1 R2 R7 R9 R12 B9 B10 B12 K2 K7 K8 Y1 Y3 Y6\nTP 0 0 none\nS Your turn: play tiles, or end the turn to draw a tile\n")
RUMMY_SETS = ("rummytile/1", 4, "TIL RBKY 13 2 2\nP 40\nC 14 11 13 12\nI 1 1 0 1\nG 0 0 0 0\nW 0\nST 1 r R3 R4 R5\nST 2 g R8 B8 K8\nST 3 r B1 B2 B3 B4\nST 4 g Y11 R11 B11\n"
               "H R1 R2 R7 R9 R12 B9 B10 B12 K2 K7 K8 Y1 Y3 Y6\nTP 0 0 none\nS Your turn: play tiles, or end the turn to draw a tile\n")


class Quiet(http.server.SimpleHTTPRequestHandler):
    extensions_map = dict(http.server.SimpleHTTPRequestHandler.extensions_map, **{".wasm": "application/wasm"})

    def log_message(self, *a):
        pass


def ui_id(name, n):
    """The core's id for a widget (ui_id in core/ui.c)."""
    h = 2166136261
    for c in name.encode():
        h = ((h ^ c) * 16777619) & 0xFFFFFFFF
    h = ((h ^ n) * 16777619) & 0xFFFFFFFF
    return (h & 0x3FFFFFFF) | 1


def spots(text):
    """The page's report of where things are: {name: (x, y)}, with the numbers of the name kept in it."""
    out = {}
    for line in text.strip().split("\n"):
        f = line.split(" ")
        if len(f) >= 3:
            out[" ".join(f[:-2])] = (int(f[-2]), int(f[-1]))
    return out


@unittest.skipUnless(os.path.exists(os.path.join(WEB, "play.wasm")), "no build (tools/build.sh)")
@unittest.skipUnless(CHROME, "no Chrome or Chromium")
class Input(unittest.TestCase):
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

    # ---- the page ----
    def open_table(self, state, size=(1280, 800), touch=False, detail=None, large=None):
        key, seats, body = state
        b = self.b
        ident = fakeserver.install(b, key, body, seats)
        b.call("Emulation.setTouchEmulationEnabled", enabled=touch)
        b.size(size[0], size[1], scale=1, mobile=touch)
        query = [k + "=" + v for k, v in (("detail", detail), ("large", large)) if v]
        b.open(self.url + ("?" + "&".join(query) if query else ""))
        self.assertTrue(b.wait("typeof Module !== 'undefined' && !!Module._pn_spots && document.getElementById('pn').width > 0"))
        self.assertTrue(b.wait(CRED % ('"ann"', 'null'), 10), "no sign-in form")
        time.sleep(0.5)
        self.assertTrue(b.wait(CRED % ('null', '"Swordfish 1997"'), 10))
        self.assertTrue(b.wait("(document.getElementById('pn').getAttribute('aria-label') || '').indexOf('lobby') >= 0", 10), "no lobby")
        b.js("location.hash = '#/table/7'; true")
        self.assertTrue(b.wait("(document.getElementById('pn').getAttribute('aria-label') || '').indexOf('table 7') >= 0", 10), "no table")
        fakeserver.remove(b, ident)
        self.assertTrue(b.wait("document.getElementById('pn').width === %d" % size[0], 10))

    def where(self, wanted):
        """The point of a named thing on the board, once the page has drawn it and the layout has stopped moving."""
        end = time.time() + 15
        last = None
        while time.time() < end:
            found = spots(self.b.js(SPOTS))
            if wanted in found and found == last:
                return found[wanted]
            last = found
            time.sleep(0.4)
        self.fail("the page has no steady %r: %s" % (wanted, sorted(spots(self.b.js(SPOTS)))[:12]))

    def things(self, prefix):
        return [k for k in spots(self.b.js(SPOTS)) if k.startswith(prefix)]

    def widgets(self, wanted=None):
        """The page's buttons, sliders and board, once the layout has stopped moving (and has a button with the name wanted)."""
        end = time.time() + 15
        last = None
        while time.time() < end:
            out = []
            for line in self.b.js(LAYOUT).strip().split("\n"):
                f = line.split(" ", 5)
                if f[0] in ("b", "s", "g"):
                    out.append((f[0], tuple(int(v) for v in f[1:5]), f[5] if len(f) > 5 else ""))
            if out == last and (wanted is None or any(label == wanted for k, r, label in out)):
                return out
            last = out
            time.sleep(0.4)
        self.fail("the page has no steady layout with %r" % wanted)

    # ---- a mouse and a finger ----
    def move(self, x, y):
        self.b.call("Input.dispatchMouseEvent", type="mouseMoved", x=x, y=y)
        time.sleep(0.12)

    def down(self, x, y):
        self.b.call("Input.dispatchMouseEvent", type="mousePressed", x=x, y=y, button="left", clickCount=1)
        time.sleep(0.08)

    def up(self, x, y):
        self.b.call("Input.dispatchMouseEvent", type="mouseReleased", x=x, y=y, button="left", clickCount=1)
        time.sleep(0.12)

    def click(self, x, y):
        self.move(x, y)
        self.down(x, y)
        self.up(x, y)

    def tap(self, x, y):
        self.b.call("Input.dispatchTouchEvent", type="touchStart", touchPoints=[{"x": x, "y": y}])
        time.sleep(0.08)
        self.b.call("Input.dispatchTouchEvent", type="touchEnd", touchPoints=[])
        time.sleep(0.15)

    def drag(self, a, c):
        self.move(*a)
        self.down(*a)
        for i in range(1, 6):
            self.move(a[0] + (c[0] - a[0]) * i / 5, a[1] + (c[1] - a[1]) * i / 5)
        self.up(*c)

    def escape(self):
        for kind in ("keyDown", "keyUp"):
            self.b.call("Input.dispatchKeyEvent", type=kind, key="Escape", code="Escape", windowsVirtualKeyCode=27)
        time.sleep(0.15)

    def cursor(self):
        return self.b.js(CURSOR)

    def shows(self, shape, why=None):
        """Whether the canvas takes the shape within a few seconds (a slow machine draws late)."""
        end = time.time() + 4
        while time.time() < end:
            if self.cursor() == shape:
                return
            time.sleep(0.1)
        self.assertEqual(self.cursor(), shape, why)

    # ---- Grid Words ----
    def test_grid_words_picks_up_a_tile_with_one_click_and_puts_it_down_with_another(self):
        self.open_table(GRIDWORDS)
        rack = self.things("rack ")
        self.assertEqual(len(rack), 7)
        r0 = self.where("rack 0")
        sq = self.where("square 8 8")
        self.move(*r0)
        self.shows("grab", "a tile on the rack can be dragged")
        self.click(*r0)
        self.shows("grabbing", "a tile in hand shows the closed hand")
        self.assertEqual(len(self.things("rack ")), 7, "the tile is still the player's until it is put down")
        self.move(*sq)
        self.shows("grabbing")
        self.click(*sq)
        self.assertEqual(len(self.things("rack ")), 6, "the second click puts the tile on the square")
        self.assertEqual(len(self.things("laid ")), 1)
        self.assertEqual(self.where("laid 0"), sq)
        self.shows("grab", "a tile laid this turn can be picked up again")
        self.assertEqual(self.b.errors, [])

    def test_grid_words_put_back_by_escape_or_by_a_click_elsewhere(self):
        self.open_table(GRIDWORDS)
        r0 = self.where("rack 0")
        sq = self.where("square 8 8")
        self.click(*r0)
        self.shows("grabbing")
        self.escape()
        self.move(r0[0] + 2, r0[1] + 2)
        self.shows("grab", "Escape put the tile back")
        self.click(*sq)
        self.assertEqual(len(self.things("laid ")), 0, "nothing is laid after Escape")
        self.click(*r0)
        self.shows("grabbing")
        gx, gy, gw, gh = [r for k, r, label in self.widgets() if k == "g"][0]
        self.click(gx + 4, gy + gh - 4)                # a corner of the board, where nothing is
        self.move(*sq)
        self.shows("default", "a click elsewhere put the tile back")
        self.click(*sq)
        self.assertEqual(len(self.things("laid ")), 0)
        self.assertEqual(len(self.things("rack ")), 7)

    def test_grid_words_a_laid_tile_is_picked_up_and_taken_back_to_the_rack(self):
        self.open_table(GRIDWORDS)
        r0 = self.where("rack 0")
        a, c = self.where("square 8 8"), self.where("square 9 8")
        self.click(*r0)
        self.click(*a)
        self.click(*a)                                 # picks the laid tile up
        self.shows("grabbing")
        self.click(*c)                                 # puts it on the next square
        self.assertEqual(self.where("laid 0"), c)
        self.click(*c)
        self.click(*self.where("rack 3"))              # and the rack takes it back
        self.assertEqual(len(self.things("laid ")), 0)
        self.assertEqual(len(self.things("rack ")), 7)

    def test_grid_words_press_drag_release_still_works(self):
        self.open_table(GRIDWORDS)
        r1 = self.where("rack 1")
        sq = self.where("square 7 8")
        self.drag(r1, sq)
        self.assertEqual(len(self.things("laid ")), 1)
        self.assertEqual(self.where("laid 0"), sq)
        # while a tile is dragged the closed hand shows
        r0 = self.where("rack 0")
        self.move(*r0)
        self.down(*r0)
        self.move(r0[0] + 40, r0[1] - 60)
        self.shows("grabbing")
        self.up(r0[0] + 40, r0[1] - 60)

    def test_grid_words_two_taps_move_a_tile_on_a_touch_screen(self):
        self.open_table(GRIDWORDS, size=(390, 844), touch=True)
        r0 = self.where("rack 0")
        sq = self.where("square 8 8")
        self.tap(*r0)
        self.assertEqual(len(self.things("rack ")), 7)
        self.tap(*sq)
        self.assertEqual(len(self.things("laid ")), 1, "the second tap puts the tile down")
        self.assertEqual(self.where("laid 0"), sq)
        self.assertEqual(self.b.errors, [])

    # ---- Rummy Tile ----
    def test_rummy_tile_picks_a_tile_with_one_click_and_puts_it_in_a_set_with_another(self):
        self.open_table(RUMMY_SETS)
        b = self.b
        r = self.where("rack 3")
        self.move(*r)
        self.shows("grab")
        self.click(*r)
        self.shows("grabbing", "a tile in hand shows the closed hand")
        self.assertEqual(len(b.js(SENT)), 0)
        self.click(*self.where("set 2"))
        self.assertTrue(b.wait(SENT + ".length === 1", 5), "the second click sent the move")
        self.assertTrue(b.js(SENT)[0].endswith("-2"), b.js(SENT))
        self.assertEqual(b.errors, [])

    def test_rummy_tile_put_back_by_escape_and_by_a_click_on_the_empty_table(self):
        self.open_table(RUMMY_SETS)
        b = self.b
        r = self.where("rack 3")
        self.click(*r)
        self.shows("grabbing")
        self.escape()
        self.move(r[0] + 2, r[1])
        self.shows("grab")
        self.click(*r)
        free = self.where("free")
        self.click(*free)
        self.move(*free)
        self.shows("default", "the click on the empty table put the tile back")
        self.click(*self.where("set 2"))
        self.assertEqual(len(b.js(SENT)), 0, "nothing was sent")

    def test_rummy_tile_press_drag_release_still_works(self):
        self.open_table(RUMMY)
        b = self.b
        r = self.where("rack 0")
        self.move(*r)
        self.down(*r)
        n = self.where("new")
        self.move((r[0] + n[0]) / 2, (r[1] + n[1]) / 2)
        self.shows("grabbing", "a tile being dragged shows the closed hand")
        self.move(*n)
        self.up(*n)
        self.assertTrue(b.wait(SENT + ".length === 1", 5), "the drop sent the move")
        self.assertTrue(b.js(SENT)[0].endswith("-n"), b.js(SENT))

    def test_rummy_tile_two_taps_move_a_tile_on_a_touch_screen(self):
        self.open_table(RUMMY_SETS, size=(844, 390), touch=True)
        b = self.b
        self.tap(*self.where("rack 3"))
        self.assertEqual(len(b.js(SENT)), 0)
        self.tap(*self.where("set 2"))
        self.assertTrue(b.wait(SENT + ".length === 1", 5))

    def test_rummy_tile_a_table_that_fits_is_not_panned(self):
        self.open_table(RUMMY_SETS)
        free = self.where("free")
        self.move(*free)
        self.shows("default", "when the whole table is in view there is nothing to pan")
        self.move(*self.where("new"))
        self.shows("default")

    # ---- Backgammon ----
    def open_backgammon(self, state=BACKGAMMON, **kw):
        """The table, once the page has the board with its legal steps (a click before that does nothing)."""
        self.open_table(state, **kw)
        self.assertTrue(self.b.wait("Array.prototype.some.call((document.getElementById('pn-mirror') || {children: []}).children, function (e) { return (e.getAttribute('aria-label') || e.textContent).indexOf('Steps') >= 0; })", 10), "no steps")

    def test_backgammon_picks_a_checker_up_with_one_click_and_drops_it_with_another(self):
        self.open_backgammon()
        b = self.b
        p13, p7 = self.where("point 13"), self.where("point 7")
        self.move(*p13)
        self.shows("grab", "a checker that can move can be picked up")
        self.click(*p13)
        self.shows("grabbing", "a checker in hand shows the closed hand")
        self.assertEqual(len(b.js(SENT)), 0, "picking a checker up sends nothing")
        self.move(*p7)
        self.shows("grabbing")
        self.click(*p7)
        self.assertTrue(b.wait(SENT + ".length === 1", 5), "the second click sent the step")
        self.assertTrue(b.js(SENT)[0].endswith("\t13-7"), b.js(SENT))
        self.assertEqual(b.errors, [])

    def test_backgammon_put_back_by_escape_by_the_same_place_or_by_a_click_elsewhere(self):
        self.open_backgammon()
        b = self.b
        p13, p7, p20 = self.where("point 13"), self.where("point 7"), self.where("point 20")
        self.click(*p13)
        self.shows("grabbing")
        self.escape()
        self.move(p13[0] + 2, p13[1])
        self.shows("grab", "Escape put the checker back")
        self.click(*p7)
        self.click(*p13)
        self.click(*p13)                                # a click on its own place puts it back
        self.move(*p20)
        self.shows("default")
        self.click(*p7)
        self.click(*p13)
        self.click(*p20)                                # and so does a click on a place with nothing to do
        self.click(*p7)
        self.assertEqual(len(b.js(SENT)), 0, "nothing was sent")

    def test_backgammon_a_move_over_both_dice_starts_with_its_first_step(self):
        self.open_backgammon()
        b = self.b
        self.click(*self.where("point 13"))
        self.click(*self.where("point 6"))              # 13 to 7 with the 6, and 7 to 6 with the 1
        self.assertTrue(b.wait(SENT + ".length >= 1", 5))
        self.assertTrue(b.js(SENT)[0].endswith("\t13-7"), b.js(SENT))
        self.assertEqual(b.errors, [])

    def test_backgammon_a_move_over_both_dice_to_a_blocked_place_is_not_offered(self):
        self.open_backgammon()
        self.click(*self.where("point 24"))
        self.click(*self.where("point 17"))             # 17 holds three of the other side's checkers
        self.click(*self.where("point 24"))
        self.click(*self.where("point 17"))
        self.assertEqual(len(self.b.js(SENT)), 0)

    def test_backgammon_press_drag_release_still_works(self):
        self.open_backgammon()
        b = self.b
        p8, p2 = self.where("point 8"), self.where("point 2")
        self.move(*p8)
        self.down(*p8)
        self.move((p8[0] + p2[0]) / 2, (p8[1] + p2[1]) / 2)
        self.shows("grabbing", "a checker being dragged shows the closed hand")
        self.move(*p2)
        self.up(*p2)
        self.assertTrue(b.wait(SENT + ".length === 1", 5), "the drop sent the step")
        self.assertTrue(b.js(SENT)[0].endswith("\t8-2"), b.js(SENT))

    def test_backgammon_a_drag_that_ends_off_the_marked_places_puts_the_checker_back(self):
        self.open_backgammon()
        p8, p20 = self.where("point 8"), self.where("point 20")
        self.drag(p8, p20)
        self.move(*p8)
        self.shows("grab", "the checker is back")
        self.click(*self.where("point 2"))
        self.assertEqual(len(self.b.js(SENT)), 0, "nothing was held, so nothing was sent")

    def test_backgammon_two_taps_move_a_checker_on_a_touch_screen(self):
        self.open_backgammon(size=(390, 844), touch=True)
        b = self.b
        self.tap(*self.where("point 24"))
        self.assertEqual(len(b.js(SENT)), 0)
        self.tap(*self.where("point 18"))
        self.assertTrue(b.wait(SENT + ".length === 1", 5), "the second tap sent the step")
        self.assertTrue(b.js(SENT)[0].endswith("\t24-18"), b.js(SENT))
        self.assertEqual(b.errors, [])

    def test_backgammon_checkers_are_drawn_on_their_points_at_every_detail(self):
        """The middle of each checker, as the page says where it is, has the checker's color on the screen: nothing is drawn over it
        (the bar once covered the checkers on it at the lowest detail), and the places are the same at every detail, with large textures
        on and off."""
        first = None
        for detail, large in [(d, l) for d in DETAILS for l in ("on", "off")]:
            with self.subTest(detail=detail, large=large):
                self.open_backgammon(BACKGAMMON_FULL, size=(1288, 856), detail=detail, large=large)
                time.sleep(1.5)
                found = spots(self.b.js(SPOTS))
                checkers = [(k, v) for k, v in sorted(found.items()) if k.startswith("checker ")]
                self.assertGreater(len(checkers), 25)
                same = {k: v for k, v in found.items()}
                self.assertEqual(first or same, same, "the places differ from those of the first detail")
                first = same
                colors = self.b.js(PIXELS % [list(v) for k, v in checkers])
                for (name, v), (r, g, b) in zip(checkers, colors):
                    if name.endswith(" w") or " w " in name:
                        self.assertTrue(r > 200 and g > 200 and b > 190, "%s at %s is %s at the %s detail" % (name, v, (r, g, b), detail))
                    else:
                        self.assertTrue(r > 140 and g < 100 and b < 100, "%s at %s is %s at the %s detail" % (name, v, (r, g, b), detail))

    def test_backgammon_a_click_picks_up_and_drops_at_every_detail(self):
        for detail in DETAILS:
            with self.subTest(detail=detail):
                self.open_backgammon(detail=detail)
                self.click(*self.where("point 13"))
                self.shows("grabbing")
                self.click(*self.where("point 7"))
                self.assertTrue(self.b.wait(SENT + ".length === 1", 5), "no step at the %s detail" % detail)
                self.assertTrue(self.b.js(SENT)[0].endswith("\t13-7"))

    def test_reversi_grid_words_and_rummy_tile_take_a_click_at_every_detail(self):
        for detail in DETAILS:
            with self.subTest(game="reversi", detail=detail):
                self.open_table(REVERSI, detail=detail)
                self.click(*self.where("square 7 7"))
                self.assertTrue(self.b.wait(SENT + ".length === 1", 5), "no move at the %s detail" % detail)
            with self.subTest(game="gridwords", detail=detail):
                self.open_table(GRIDWORDS, detail=detail)
                self.click(*self.where("rack 0"))
                self.click(*self.where("square 8 8"))
                self.assertEqual(len(self.things("laid ")), 1, "no tile laid at the %s detail" % detail)
            with self.subTest(game="rummytile", detail=detail):
                self.open_table(RUMMY_SETS, detail=detail)
                self.click(*self.where("rack 3"))
                self.click(*self.where("set 2"))
                self.assertTrue(self.b.wait(SENT + ".length === 1", 5), "no move at the %s detail" % detail)
    # ---- Backgammon's automatic roll and end of turn (the page's own clock: five seconds each) ----
    def test_backgammon_rolls_by_itself_after_five_seconds(self):
        self.open_table(BACKGAMMON_ROLL)
        t0 = time.time()
        self.assertFalse(self.b.js(SENT), "nothing is sent at the start")
        self.assertTrue(self.b.wait(SENT + ".length === 1", 12), "the roll was not sent")
        self.assertGreater(time.time() - t0, 3.5)
        self.assertTrue(self.b.js(SENT)[0].endswith("\troll"), self.b.js(SENT))
        self.assertEqual(self.b.errors, [])

    def test_backgammon_a_click_stops_the_automatic_roll(self):
        self.open_table(BACKGAMMON_ROLL)
        self.click(*self.where("point 20"))
        time.sleep(7)
        self.assertEqual(len(self.b.js(SENT)), 0, "a click left the roll to the player")

    def test_backgammon_a_key_stops_the_automatic_roll(self):
        self.open_table(BACKGAMMON_ROLL)
        # the countdown starts when the table is drawn and says so, and a key pressed before that has nothing to stop. Right after the sign-in
        # the keys still go to the sign-in form, which the page lets be, so they go to the canvas only once it has the focus.
        self.assertTrue(self.b.wait("document.getElementById('pn-live').textContent.indexOf('Rolling in') >= 0"
                                    " && document.activeElement === document.getElementById('pn')", 15), "no countdown, or no focus on the canvas")
        self.escape()
        time.sleep(7)
        self.assertEqual(len(self.b.js(SENT)), 0)

    def test_backgammon_ends_the_turn_by_itself_once_nothing_is_left(self):
        self.open_table(BACKGAMMON_END)
        self.assertTrue(self.b.wait(SENT + ".length === 1", 12), "END was not sent")
        self.assertTrue(self.b.js(SENT)[0].startswith("END\t"), self.b.js(SENT))

    def test_backgammon_the_setting_turns_the_automatic_roll_off(self):
        self.b.open(self.url)
        self.assertTrue(self.b.wait("typeof Module !== 'undefined'", 10))
        self.b.js("localStorage.setItem('pn-autoturn', 'off'); true")
        try:
            self.open_table(BACKGAMMON_ROLL)
            time.sleep(7)
            self.assertEqual(len(self.b.js(SENT)), 0, "nothing is rolled with the setting off")
        finally:
            self.b.js("localStorage.removeItem('pn-autoturn'); true")

    # ---- Reversi, Cannon Fire and the interface ----
    def test_reversi_a_square_to_press_is_the_pointing_hand_and_a_click_plays(self):
        self.open_table(REVERSI)
        sq = self.where("square 7 7")
        self.move(*self.where("square 0 0"))
        self.shows("default", "a square that cannot be played is the arrow")
        self.move(*sq)
        self.shows("pointer", "a square to press is the pointing hand")
        self.click(*sq)
        self.assertTrue(self.b.wait(SENT + ".length === 1", 5))
        self.assertTrue(self.b.js(SENT)[0].endswith("h8"))

    def test_buttons_are_the_pointing_hand_and_sliders_are_the_open_hand(self):
        self.open_table(CANNON)
        b = self.b
        widgets = self.widgets("Fire")
        buttons = [r for k, r, label in widgets if k == "b" and label == "Fire"]
        sliders = [r for k, r, label in widgets if k == "s"]
        self.assertTrue(buttons and sliders)
        x, y, w, h = buttons[0]
        self.move(x + w / 2, y + h / 2)
        self.shows("pointer", "a button is the pointing hand")
        x, y, w, h = sliders[0]
        self.move(x + w / 2, y + h / 2)
        self.shows("grab", "a slider can be dragged")
        self.down(x + w / 2, y + h / 2)
        self.shows("grabbing")
        self.up(x + w / 2, y + h / 2)
        self.shows("grab")
        board = [r for k, r, label in widgets if k == "g"][0]
        self.move(board[0] + board[2] / 2, board[1] + board[3] / 2)
        self.shows("crosshair", "aiming has its own shape")
        self.assertEqual(b.errors, [])

    def test_links_and_buttons_show_the_pointing_hand_and_plain_space_the_arrow(self):
        self.open_table(REVERSI)
        widgets = self.widgets("Table talk")
        for label in ("Table talk", "Back to the lobby", "ann"):
            x, y, w, h = [r for k, r, name in widgets if k == "b" and name == label][0]
            self.move(x + w / 2, y + h / 2)
            self.shows("pointer", "%s is pressed, so it shows the pointing hand" % label)
        # a point at the left edge of the board, beside the squares, where nothing is
        board = [r for k, r, name in widgets if k == "g"][0]
        self.move(board[0] + 4, board[1] + board[3] / 2)
        self.shows("default", "plain space is the arrow")
        self.move(self.where("square 7 7")[0], self.where("square 7 7")[1])
        self.shows("pointer")
        self.move(board[0] + 4, board[1] + board[3] / 2)
        self.shows("default", "the pointing hand went away with the square")

    def test_a_text_field_is_the_text_cursor(self):
        self.open_table(REVERSI)
        x, y, w, h = [r for k, r, name in self.widgets("Table talk") if k == "b" and name == "Table talk"][0]
        self.click(x + w / 2, y + h / 2)
        x, y, w, h = [r for k, r, name in self.widgets("Say") if k == "b" and name == "Say"][0]
        self.move(x + w / 2, y + h / 2)
        self.shows("pointer", "the Say button is pressed")
        self.move(x - 30, y + h / 2)
        self.shows("text", "the field beside the button takes text")

    def test_a_movable_tile_is_the_open_hand_and_a_dragged_one_the_closed_hand(self):
        self.open_table(GRIDWORDS)
        r0 = self.where("rack 0")
        self.move(self.where("square 8 8")[0], self.where("square 8 8")[1])
        self.shows("default", "a square with nothing to move is the arrow")
        self.move(*r0)
        self.shows("grab", "a tile on the rack can be moved")
        self.down(*r0)
        self.move(r0[0] + 30, r0[1] - 30)
        self.move(r0[0] + 60, r0[1] - 60)
        self.shows("grabbing", "a tile being dragged")
        self.up(r0[0] + 60, r0[1] - 60)

    # ---- scroll bars ----
    def lobby(self, size):
        b = self.b
        key, seats, body = REVERSI
        ident = fakeserver.install(b, key, body, seats)
        b.size(size[0], size[1], scale=1)
        b.open(self.url)
        self.assertTrue(b.wait("typeof Module !== 'undefined' && !!Module._pn_spots && document.getElementById('pn').width > 0"))
        self.assertTrue(b.wait(CRED % ('"ann"', 'null'), 10))
        time.sleep(0.5)
        self.assertTrue(b.wait(CRED % ('null', '"Swordfish 1997"'), 10))
        self.assertTrue(b.wait("(document.getElementById('pn').getAttribute('aria-label') || '').indexOf('lobby') >= 0", 10), "no lobby")
        fakeserver.remove(b, ident)
        self.assertTrue(b.wait("document.getElementById('pn').width === %d" % size[0], 10))
        time.sleep(0.5)

    def bar_rows(self, w, h, step=6):
        """The rows at the right edge where the pointer is over a scroll bar's thumb (the open hand)."""
        rows = []
        for y in range(4, h - 4, step):
            self.move(w - 5, y)
            if self.cursor() == "grab":
                rows.append(y)
        return rows

    def test_a_scroll_bar_shows_only_when_the_page_is_longer_than_the_window(self):
        self.lobby((390, 420))
        rows = self.bar_rows(390, 420)
        self.assertTrue(rows, "a lobby longer than the window has a scroll bar")
        self.lobby((1280, 800))
        self.assertEqual(self.bar_rows(1280, 800, 20), [], "a lobby that fits has none")

    def test_a_scroll_bar_can_be_dragged(self):
        self.lobby((390, 420))
        rows = self.bar_rows(390, 420)
        self.assertTrue(rows)
        top = rows[0]
        self.move(385, top + 3)
        self.down(385, top + 3)
        self.shows("grabbing")
        self.move(385, top + 60)
        self.move(385, top + 120)
        self.up(385, top + 120)
        after = self.bar_rows(390, 420)
        self.assertTrue(after and after[0] > top + 40, "the bar moved down with the pointer: %s then %s" % (rows, after))

    # ---- scrolling with momentum ----
    def open_lobby(self, size, touch=False, motd=None):
        """The lobby of the page, signed in as ann, with a message of the day when there are lines for it."""
        b = self.b
        key, seats, body = REVERSI
        ident = fakeserver.install(b, key, body, seats, motd)
        b.call("Emulation.setTouchEmulationEnabled", enabled=touch)
        b.size(size[0], size[1], scale=1, mobile=touch)
        if motd:
            # a message of the day that a page closed is not shown again to the same browser: start from a browser that has seen none
            b.open(self.url)
            self.assertTrue(b.wait("typeof Module !== 'undefined' && !!Module._pn_spots && document.getElementById('pn').width > 0"))
            b.js("try { localStorage.clear(); } catch (e) { } true")
        b.open(self.url)
        self.assertTrue(b.wait("typeof Module !== 'undefined' && !!Module._pn_spots && document.getElementById('pn').width > 0"))
        mid = ui_id("motd", 1)
        if motd:
            # the message of the day comes up first, over the sign-in: it is closed, and opened again from the lobby's bar
            self.area_when(mid, lambda a: a[1] is not None, 15)
            self.escape()
            time.sleep(0.3)
        self.assertTrue(b.wait(CRED % ('"ann"', 'null'), 10))
        time.sleep(0.5)
        self.assertTrue(b.wait(CRED % ('null', '"Swordfish 1997"'), 10))
        self.assertTrue(b.wait("(document.getElementById('pn').getAttribute('aria-label') || '').indexOf('lobby') >= 0", 10), "no lobby")
        fakeserver.remove(b, ident)
        self.assertTrue(b.wait("document.getElementById('pn').width === %d" % size[0], 10))
        if motd:
            for kind, r, label in self.widgets("Message of the day"):
                if label == "Message of the day":
                    self.tap(r[0] + r[2] / 2, r[1] + r[3] / 2) if touch else self.click(r[0] + r[2] / 2, r[1] + r[3] / 2)
            self.area_when(mid, lambda a: a[1] is not None and a[1] > 500)

    def test_settings_has_large_textures_checked_in_the_browser_and_keeps_what_the_player_chose(self):
        """The browser starts with Large textures on. The player's own choice is kept, and it comes before the start."""
        b = self.b
        mirror = """(function () {
          var m = document.getElementById('pn-mirror');
          return m ? Array.prototype.map.call(m.children, function (e) { return [e.getAttribute('data-k'), e.getAttribute('aria-label') || e.textContent]; }) : [];
        })()"""
        press = """(function (l) {
          var m = document.getElementById('pn-mirror');
          var c = Array.prototype.filter.call(m ? m.children : [], function (e) { return (e.getAttribute('aria-label') || e.textContent) === l && e.tagName === 'BUTTON'; });
          if (!c.length) return 0;
          c[0].click();
          return 1;
        })(%s)"""

        def wait_for(item):
            end = time.time() + 10
            while time.time() < end:
                if item in b.js(mirror):
                    return
                time.sleep(0.2)
            self.fail("the page has no %r: %s" % (item, b.js(mirror)))

        def press_item(label):
            end = time.time() + 10
            while time.time() < end:
                if b.js(press % json.dumps(label)):
                    return
                time.sleep(0.2)
            self.fail("the page has no button %r" % label)

        b.open(self.url)
        self.assertTrue(b.wait("typeof Module !== 'undefined' && !!Module._pn_spots && document.getElementById('pn').width > 0"))
        b.js("try { localStorage.clear(); } catch (e) { } true")
        self.open_lobby((1000, 700))
        press_item("Settings")
        wait_for(["C", "Large textures"])
        self.assertEqual(b.js("localStorage.getItem('pn-large')"), None, "nothing is kept until the player chooses")
        press_item("Large textures")
        wait_for(["c", "Large textures"])
        press_item("Save")
        self.assertTrue(b.wait("localStorage.getItem('pn-large') === 'off'", 10))
        self.open_lobby((1000, 700))
        press_item("Settings")
        wait_for(["c", "Large textures"])
        self.assertEqual(b.errors, [])

    def area(self, ident):
        """Where a scroll area is scrolled to and the most it can scroll, in points, and whether any area still moves."""
        found = spots(self.b.js(SPOTS))
        y, mx = found.get("scroll %d" % ident, (None, None))
        return (None if y is None else y / 10.0), (None if mx is None else mx / 10.0), bool(found.get("scrolls moving", (0, 0))[0])

    def area_when(self, ident, test, secs=10):
        end = time.time() + secs
        got = None
        while time.time() < end:
            got = self.area(ident)
            if got[0] is not None and test(got):
                return got
            time.sleep(0.05)
        self.fail("the scroll area did not get there: %s" % (got,))

    def swipe(self, x, y0, y1, steps=10, gap=0.012):
        """A finger down at y0, drawn to y1 in steps, and lifted without a pause. The events carry their own times, so the finger
        moves at the same speed on a slow machine, where the calls take longer than the gaps between the steps."""
        call = self.b.call
        t = time.time()
        call("Input.dispatchTouchEvent", type="touchStart", touchPoints=[{"x": x, "y": y0}], timestamp=t)
        for i in range(1, steps + 1):
            time.sleep(gap)
            call("Input.dispatchTouchEvent", type="touchMove", touchPoints=[{"x": x, "y": y0 + (y1 - y0) * i / steps}], timestamp=t + gap * i)
        call("Input.dispatchTouchEvent", type="touchEnd", touchPoints=[], timestamp=t + gap * (steps + 1))

    def record(self, ident, on):
        """A recorder in the page that reads the scroll area in every frame the browser draws: [time in ms, place, moving]."""
        if on:
            self.b.js("""(function () {
              window.__tr = []; window.__rec = true;
              var p = Module._malloc(16000);
              (function loop(t) {
                if (!window.__rec) { Module._free(p); return; }
                Module._pn_spots(p, 16000);
                var s = Module.UTF8ToString(p), m = new RegExp('scroll %d (-?\\\\d+)').exec(s), g = /scrolls moving (\\d)/.exec(s);
                window.__tr.push([t, m ? +m[1] / 10 : null, g ? +g[1] : 0]);
                requestAnimationFrame(loop);
              })(0);
              return true;
            })()""" % ident)
            return None
        self.b.js("window.__rec = false; true")
        time.sleep(0.2)
        return self.b.js("window.__tr")

    MOTD = ["    line %d of a long message of the day, in columns" % i for i in range(1, 121)]

    def test_a_fling_goes_on_after_the_finger_lets_go_and_slows_to_a_stop(self):
        self.open_lobby((390, 700), touch=True, motd=self.MOTD)
        mid = ui_id("motd", 1)
        self.area_when(mid, lambda a: a[1] > 500)
        self.record(mid, True)
        # when the page handles the release
        self.b.js("window.__up = 0; document.getElementById('pn').addEventListener('pointerup', function () { window.__up = performance.now(); }, true); true")
        self.swipe(195, 410, 260)
        self.assertTrue(self.b.wait("window.__up > 0", 10), "the page did not get the release")
        released = self.b.js("window.__up")
        self.area_when(mid, lambda a: not a[2])
        trace = self.record(mid, False)
        # the frames drawn from the first one that moved to the last: the content keeps moving after the release, slows down, and stops
        ys = [t[1] for t in trace if t[1] is not None]
        first = next(i for i, y in enumerate(ys) if y > 0)
        ys = ys[first:]
        t0 = trace[first][0]
        moved = [(round(t[0] - t0), t[1]) for t in trace[first:] if t[1] is not None]
        print("\nthe message of the day after a swipe (frame time in ms, place in points)")
        print("  " + "  ".join("%d:%.1f" % m for m in moved[::max(1, len(moved) // 36)]))
        # when the content stops, the core puts it on the nearest whole point, which can be up to half a point back (halt in ui.c),
        # and the frames after that all show the same place. So the check goes up to the last frame that was still in motion.
        end = ys[-1]
        rest = len(ys) - 1
        while rest > 0 and ys[rest - 1] == end:
            rest -= 1
        moving = ys[:rest]
        back = [(a, b) for a, b in zip(moving, moving[1:]) if b < a]
        self.assertFalse(back, "the content only goes forward: %s" % back[:5])
        self.assertTrue(end > 100, "it went somewhere: %s" % end)
        # the last step is the snap to a whole point and the last bit of the slide (a frame moves things for at most MAX_STEP in ui.c)
        self.assertTrue(abs(moving[-1] - end) <= 1.2, "it came to rest by itself: %s" % ys[-3:])
        # the way it went in each third of the time from the release to the last frame in motion gets shorter
        # (the thirds are of the time, not of the frames, because a slow machine draws frames unevenly, and they start at the release,
        # because on a slow machine the finger's drag can take longer than the slide)
        ts = [t[0] for t in trace[first:] if t[1] is not None]
        span = ts[rest - 1] - released
        self.assertTrue(span > 0, "it went on after the release")

        def at(ms):
            """The place at a time after the release, between the two frames around it (a slow machine skips frames)."""
            t = released + ms
            if t <= ts[0]:
                return ys[0]
            i = max(k for k in range(len(ts)) if ts[k] <= t)
            if i == len(ts) - 1 or ts[i + 1] == ts[i]:
                return ys[i]
            return ys[i] + (ys[i + 1] - ys[i]) * (t - ts[i]) / (ts[i + 1] - ts[i])
        thirds = [at(span / 3) - at(0), at(2 * span / 3) - at(span / 3), at(span) - at(2 * span / 3)]
        self.assertTrue(thirds[0] > thirds[1] > thirds[2] or thirds[2] == 0, "it slows down: %s" % thirds)
        # the release was not the end of it: a good part of the way was after the finger lifted
        self.assertTrue(len(ys) > 15, "frames were drawn after the release: %d" % len(ys))
        self.assertFalse(self.area(mid)[2])
        # at rest the scrolling asks for no frames: the page draws about a frame a second for its clock and polling, and sixty while content moves
        before = self.b.js("window.__frames")
        time.sleep(1.5)
        self.assertTrue(self.b.js("window.__frames") - before <= 3, "frames while idle: %d" % (self.b.js("window.__frames") - before))
        self.assertTrue(len(trace) > 25, "frames while moving: %d" % len(trace))
        self.assertEqual(self.b.errors, [])

    def test_a_touch_on_moving_content_stops_it(self):
        self.open_lobby((390, 700), touch=True, motd=self.MOTD)
        mid = ui_id("motd", 1)
        self.area_when(mid, lambda a: a[1] > 500)
        self.swipe(195, 410, 260)
        self.area_when(mid, lambda a: a[2])
        self.b.call("Input.dispatchTouchEvent", type="touchStart", touchPoints=[{"x": 195, "y": 400}])
        time.sleep(0.15)
        at = self.area(mid)
        self.assertFalse(at[2], "the touch stopped it")
        time.sleep(0.5)
        self.assertEqual(self.area(mid)[0], at[0], "and it stays there")
        self.b.call("Input.dispatchTouchEvent", type="touchEnd", touchPoints=[])

    def test_the_wheel_moves_a_page_in_eased_steps(self):
        self.open_lobby((900, 700), motd=self.MOTD)
        mid = ui_id("motd", 1)
        self.area_when(mid, lambda a: a[1] > 500)
        self.record(mid, True)
        self.b.call("Input.dispatchMouseEvent", type="mouseWheel", x=450, y=350, deltaX=0, deltaY=100)
        time.sleep(0.8)
        trace = self.record(mid, False)
        ys = [t[1] for t in trace if t[1] is not None]
        between = sorted(set(y for y in ys if 0 < y < 100))
        self.assertTrue(len(between) >= 3, "the step is drawn in between: %s" % ys)
        self.assertEqual(ys[-1], 100)
        self.assertEqual(self.b.errors, [])

    def test_the_talk_follows_new_lines_and_leaves_a_log_that_was_scrolled_up(self):
        self.open_table(REVERSI, size=(390, 700), touch=True)
        b = self.b
        for i in range(30):
            b.js("__chat('line %d said a little while ago, and it is long enough to wrap on a narrow screen')" % (i + 1))
        self.assertTrue(b.wait("window.__sent.filter(function (l) { return l.indexOf('EVENTS') === 0; }).length > 3", 10))
        chat = None
        for kind, r, label in self.widgets():
            if label.startswith("Table talk"):
                chat = r
        self.assertTrue(chat, "a chat button")
        self.tap(chat[0] + chat[2] / 2, chat[1] + chat[3] / 2)
        cid = ui_id("chat", 3)
        got = self.area_when(cid, lambda a: a[1] > 200 and abs(a[0] - a[1]) < 0.5)
        # a line that comes in while the log is open scrolls into view
        b.js("__chat('the newest line')")
        end = time.time() + 10
        grown = got
        while time.time() < end:
            grown = self.area(cid)
            if grown[1] > got[1] + 5 and abs(grown[0] - grown[1]) < 0.5:
                break
            time.sleep(0.1)
        self.assertTrue(grown[1] > got[1] + 5 and abs(grown[0] - grown[1]) < 0.5, "the log follows its end: %s then %s" % (got, grown))
        # the player scrolls back to read, and a new line leaves the log where it is
        self.swipe(195, 250, 480)
        up = self.area_when(cid, lambda a: not a[2])
        self.assertTrue(up[0] < up[1] - 100, "scrolled up: %s" % (up,))
        b.js("__chat('another line, said while the player reads')")
        self.area_when(cid, lambda a: a[1] > up[1] + 5)
        time.sleep(1.0)
        later = self.area(cid)
        self.assertEqual(later[0], up[0], "the log stayed where the player left it")
        labels = [label for kind, r, label in self.widgets()]
        self.assertTrue(any(label.startswith("New messages") for label in labels), "a mark says so: %s" % labels)
        # the mark takes the log to the end
        for kind, r, label in self.widgets():
            if label.startswith("New messages"):
                self.tap(r[0] + r[2] / 2, r[1] + r[3] / 2)
        self.area_when(cid, lambda a: abs(a[0] - a[1]) < 0.5)
        time.sleep(0.3)
        self.assertFalse(any(label.startswith("New messages") for kind, r, label in self.widgets()), "the mark is gone")
        self.assertEqual(self.b.errors, [])


if __name__ == "__main__":
    unittest.main()
