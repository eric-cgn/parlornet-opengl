"""The sign-in screen's Stay signed in box, in the built page (tools/build.sh, in build/web) in headless Chrome. The
first class talks to a parlor of canned answers (fakeserver.py). It checks that the box starts checked in the browser
and can be cleared and ticked on a fresh screen before any name is typed, that the device keeps the player's choice
and the choice wins over the start, that a password manager's fill and its sign-in use the box
as it stands, that the form carries the attributes managers look for, and that the box is in sight at the sizes of
phones, with and without a keyboard. The second class does the sign-in against a real server and checks that the
sign-in key is saved when the box was ticked and not saved when it was not. SIGNIN_SHOTS names a folder that takes a
screenshot of each size, for looking at. Skipped without the build or without Chrome, and the second class without
PARLORNET_SERVER (see test_server.py)."""
import functools
import http.server
import json
import os
import sys
import threading
import time
import unittest

import fakeserver
import stack
from browser import Browser, find_chrome

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WEB = os.path.join(ROOT, "build", "web")
CHROME = find_chrome()
SHOTS = os.environ.get("SIGNIN_SHOTS")

BOARD = ("reversi/1", "BRD 8 8\nR 1 00000000\nW 0\nS Your move\n", 2)
# the form's own parts and how a password manager touches them
FORM = """(function () {
  var f = document.querySelector('form.pn-cred');
  if (!f) return null;
  var u = f.querySelector('input[name=username]'), p = f.querySelector('input[type=password]'), c = f.querySelector('input[type=checkbox]'),
      b = f.querySelector('button[type=submit]'), l = c ? c.closest('label') : null;
  function box(e) { if (!e) return null; var r = e.getBoundingClientRect(); return [r.left, r.top, r.width, r.height]; }
  function attrs(e) {
    var o = {};
    ['name', 'type', 'id', 'autocomplete', 'autocapitalize', 'autocorrect', 'spellcheck', 'enterkeyhint', 'inputmode'].forEach(function (a) { o[a] = e.getAttribute(a); });
    return o;
  }
  return {user: attrs(u), pass: attrs(p), stay: c ? attrs(c) : null, userBox: box(u), passBox: box(p), stayBox: box(l), buttonBox: box(b),
          order: Array.prototype.map.call(f.elements, function (e) { return e.name || e.type; }), label: l ? l.textContent : null,
          checked: c ? c.checked : null, name: u.value, secret: p.value, stored: localStorage.getItem('pn-stay'),
          inView: [innerWidth, innerHeight]};
})()"""
# a manager's fill: values set as a script sets them, with the events a test asks for, then the box, then the form sent
FILL = """(function (n, p, events, tick, how) {
  var f = document.querySelector('form.pn-cred');
  var u = f.querySelector('input[name=username]'), s = f.querySelector('input[type=password]'), c = f.querySelector('input[type=checkbox]');
  function set(e, v) {
    var d = Object.getOwnPropertyDescriptor(HTMLInputElement.prototype, 'value');
    d.set.call(e, v);
    if (events) ['input', 'change'].forEach(function (k) { e.dispatchEvent(new Event(k, {bubbles: true})); });
  }
  set(u, n); set(s, p);
  if (tick !== null) { c.checked = tick; if (events) c.dispatchEvent(new Event('change', {bubbles: true})); }
  if (how === 'button') f.querySelector('button[type=submit]').click(); else f.requestSubmit();
  return 1;
})(%s, %s, %s, %s, %s)"""
# the colors of the canvas at a point, in the page's own points
PIXEL = """(function (x, y) {
  var cv = document.getElementById('pn'), c = document.createElement('canvas'), k = cv.width / cv.clientWidth;
  c.width = cv.width; c.height = cv.height;
  var g = c.getContext('2d'); g.drawImage(cv, 0, 0);
  var d = g.getImageData(Math.round(x * k), Math.round(y * k), 1, 1).data;
  return [d[0], d[1], d[2]];
})(%s, %s)"""
ACCENT = (0xe3, 0xa8, 0x3c)
# where the canvas has the color of a refusal's message: any, and how far down it reaches (device pixels)
REDS = """(function () {
  var cv = document.getElementById('pn'), c = document.createElement('canvas');
  c.width = cv.width; c.height = cv.height;
  var g = c.getContext('2d'); g.drawImage(cv, 0, 0);
  var d = g.getImageData(0, 0, c.width, c.height).data, low = -1;
  for (var y = 0; y < c.height; y++) for (var x = 0; x < c.width; x++) {
    var k = (y * c.width + x) * 4;
    if (d[k] > 200 && d[k + 1] > 80 && d[k + 1] < 140 && d[k + 2] > 70 && d[k + 2] < 130) low = y;
  }
  return low;
})()"""
RED = "(%s) > 0" % REDS
RED_BOTTOM = REDS
MIRROR = """(function () {
  var m = document.getElementById('pn-mirror');
  return m ? Array.prototype.map.call(m.children, function (e) { return [e.getAttribute('data-k'), e.getAttribute('aria-label') || e.textContent]; }) : [];
})()"""
CLICK_MIRROR = """(function (l) {
  var m = document.getElementById('pn-mirror');
  var c = Array.prototype.filter.call(m ? m.children : [], function (e) { return e.textContent === l && e.tagName === 'BUTTON'; });
  if (!c.length) return 0;
  c[0].click();
  return 1;
})(%s)"""


class Quiet(http.server.SimpleHTTPRequestHandler):
    extensions_map = dict(http.server.SimpleHTTPRequestHandler.extensions_map, **{".wasm": "application/wasm"})

    def log_message(self, *a):
        pass


class Pages:
    """What both classes do with the browser: mouse clicks, the form's report and the waits."""

    def form(self, secs=15):
        end = time.time() + secs
        while time.time() < end:
            f = self.b.js(FORM)
            if f and f["stayBox"] and f["stayBox"][3] > 0 and f["passBox"][2] > 0:
                return f
            time.sleep(0.2)
        self.fail("the page has no sign-in form")

    def steady(self):
        """The form once the layout has stopped moving."""
        last, end = None, time.time() + 10
        while time.time() < end:
            f = self.form()
            if f["stayBox"] == last:
                return f
            last = f["stayBox"]
            time.sleep(0.3)
        return f

    def mouse(self, x, y):
        self.b.call("Input.dispatchMouseEvent", type="mouseMoved", x=x, y=y)
        for kind in ("mousePressed", "mouseReleased"):
            self.b.call("Input.dispatchMouseEvent", type=kind, x=x, y=y, button="left", clickCount=1)
        time.sleep(0.2)

    def click_stay(self, where=0.5):
        """A click on the box's rectangle, at where of its width (0.5 is the middle, 0.9 is by its right edge)."""
        x, y, w, h = self.form()["stayBox"]
        self.mouse(x + w * where, y + h / 2)

    def checked(self):
        return self.form()["checked"]

    def set_stay(self, on):
        """Leaves the box checked or clear, pressing it only when it is not so already."""
        if self.checked() != on:
            self.click_stay()
        self.assertEqual(self.checked(), on)

    def drawn_on(self):
        """Whether the canvas draws the box as ticked: the box's corner has the accent color."""
        x, y, w, h = self.form()["stayBox"]
        return tuple(self.b.js(PIXEL % (x + 4, y + h / 2 - 7))) == ACCENT

    def shot(self, name):
        if SHOTS:
            os.makedirs(SHOTS, exist_ok=True)
            self.b.screenshot(os.path.join(SHOTS, name + ".png"))

    def say(self, text):
        end = time.time() + 10
        while time.time() < end:
            if any(t == text for _, t in self.b.js(MIRROR)):
                return
            time.sleep(0.2)
        self.fail("the screen has no %r: %s" % (text, self.b.js(MIRROR)))


@unittest.skipUnless(os.path.exists(os.path.join(WEB, "play.wasm")), "no build (tools/build.sh)")
@unittest.skipUnless(CHROME, "no Chrome or Chromium")
class SignIn(Pages, unittest.TestCase):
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

    def setUp(self):
        self.ident = fakeserver.install(self.b, *BOARD)

    def tearDown(self):
        fakeserver.remove(self.b, self.ident)

    def open(self, size=(390, 844), fresh=True):
        b = self.b
        b.call("Emulation.setTouchEmulationEnabled", enabled=False)
        b.size(size[0], size[1], scale=2, mobile=True)
        b.open(self.url)
        self.assertTrue(b.wait("typeof Module !== 'undefined' && !!Module._pn_cred_stay && document.getElementById('pn').width > 0"))
        if fresh:
            b.js("localStorage.clear(); true")
            b.open(self.url)
            self.assertTrue(b.wait("typeof Module !== 'undefined' && document.getElementById('pn').width > 0"))
        return self.steady()

    def sent(self):
        return self.b.js("window.__sent")

    def verbs(self):
        return [l.split("\t")[0] + ("\t" + l.split("\t")[1] if l.startswith("KEY") else "") for l in self.sent()]

    # ---- the box before any name is typed ----
    def test_the_box_starts_checked_and_can_be_cleared_and_ticked_on_a_fresh_screen_before_a_name_is_typed(self):
        f = self.open()
        self.assertEqual(f["name"], "")
        self.assertEqual(f["checked"], True, "it starts checked in the browser")
        self.assertEqual(f["stored"], None, "and nothing is kept until the player chooses")
        self.assertTrue(self.drawn_on(), "the canvas draws the box ticked")
        self.click_stay()
        f = self.form()
        self.assertEqual((f["checked"], f["name"], f["secret"]), (False, "", ""))
        self.assertEqual(f["stored"], "off")
        self.assertFalse(self.drawn_on())
        self.click_stay()
        self.assertEqual((self.checked(), self.form()["stored"]), (True, "on"))
        self.assertTrue(self.drawn_on())

    def test_the_label_is_part_of_the_hit_area_and_the_box_is_44_points(self):
        f = self.open()
        x, y, w, h = f["stayBox"]
        self.assertGreaterEqual(h, 44)
        self.assertGreaterEqual(w, 44)
        # the middle of the words and the far end of the row both press it, and the point is the box's own control
        self.click_stay(0.45)
        self.assertFalse(self.checked())
        self.click_stay(0.95)
        self.assertTrue(self.checked())
        self.assertEqual(self.b.js("document.elementFromPoint(%f, %f).type" % (x + w * 0.5, y + h / 2)), "checkbox")
        self.assertEqual(f["label"], "Stay signed in")

    def test_the_state_is_kept_across_a_reload(self):
        self.open()
        self.click_stay()
        f = self.open(fresh=False)
        self.assertFalse(f["checked"], "the reload keeps the box clear, where the player cleared it, and does not check it again")
        self.assertFalse(self.drawn_on())
        self.click_stay()
        f = self.open(fresh=False)
        self.assertTrue(f["checked"], "and keeps it ticked")
        self.assertTrue(self.drawn_on())

    def test_the_screen_reader_has_one_labeled_check_box(self):
        self.open()
        self.assertEqual([t for k, t in self.b.js(MIRROR) if "tay" in t], [], "the canvas's own copy has no second box")
        self.assertEqual(self.b.js("document.querySelectorAll('form.pn-cred label input[type=checkbox]').length"), 1)
        self.assertEqual(self.b.js("document.querySelector('form.pn-cred input[type=checkbox]').labels[0].textContent"), "Stay signed in")

    # ---- the form for password managers ----
    def test_the_form_has_the_attributes_that_managers_on_phones_look_for(self):
        f = self.open()
        u, p, c = f["user"], f["pass"], f["stay"]
        self.assertEqual((u["name"], u["type"], u["autocomplete"]), ("username", "text", "username"))
        self.assertEqual((p["name"], p["type"], p["autocomplete"]), ("password", "password", "current-password"))
        for e in (u, p):
            self.assertEqual((e["autocapitalize"], e["autocorrect"], e["spellcheck"]), ("off", "off", "false"))
        self.assertEqual((u["enterkeyhint"], p["enterkeyhint"]), ("next", "go"))
        self.assertEqual((c["type"], c["name"]), ("checkbox", "remember"))
        self.assertEqual(self.b.js("document.querySelector('form.pn-cred').method"), "post")
        self.assertEqual(self.b.js("document.querySelector('form.pn-cred button[type=submit]').textContent"), "Sign in")

    def test_the_box_is_between_the_password_and_the_button_in_the_tab_order_and_on_the_screen(self):
        f = self.open()
        self.assertEqual(f["order"], ["username", "password", "remember", "submit"])
        passbottom = f["passBox"][1] + f["passBox"][3]
        sx, sy, sw, sh = f["stayBox"]
        bx, by, bw, bh = f["buttonBox"]
        self.assertGreaterEqual(sy, passbottom)
        self.assertTrue(sy + sh <= by or sx + sw <= bx, "above the button, or in front of it on the same row")

    # ---- what a password manager does ----
    def fill_and_sign_in(self, events, tick, how="submit", stay_before=None):
        f = self.open()
        if stay_before is not None:
            self.set_stay(stay_before)
        self.b.js(FILL % (json.dumps("ann"), json.dumps("Swordfish 1997"), json.dumps(events), json.dumps(tick), json.dumps(how)))
        self.assertTrue(self.b.wait("(document.getElementById('pn').getAttribute('aria-label') || '').indexOf('lobby') >= 0", 10), "no lobby")
        return f

    def test_a_fill_with_no_events_signs_in_and_a_box_ticked_before_asks_for_a_key(self):
        self.fill_and_sign_in(False, None, stay_before=True)
        self.assertIn("SIGNIN", self.verbs())
        self.assertIn("ANSWER", self.verbs())
        self.assertIn("KEY\tNEW", self.verbs())
        self.assertTrue([l for l in self.sent() if l.startswith("ANSWER\tpassword\tSwordfish 1997")])

    def test_a_fill_with_no_events_and_a_box_cleared_asks_for_no_key(self):
        self.fill_and_sign_in(False, None, stay_before=False)
        self.assertIn("ANSWER", self.verbs())
        self.assertNotIn("KEY\tNEW", self.verbs())

    def test_a_fill_with_input_and_change_events_uses_the_box(self):
        self.fill_and_sign_in(True, None, stay_before=True)
        self.assertIn("KEY\tNEW", self.verbs())

    def test_the_manager_sends_the_form_by_pressing_its_button(self):
        self.fill_and_sign_in(True, None, how="button", stay_before=False)
        self.assertIn("ANSWER", self.verbs())
        self.assertNotIn("KEY\tNEW", self.verbs())

    def test_a_manager_that_ticks_the_box_itself_with_no_event_is_heard_when_it_sends_the_form(self):
        self.fill_and_sign_in(False, True, stay_before=False)
        self.assertIn("KEY\tNEW", self.verbs())
        self.assertEqual(self.b.js("localStorage.getItem('pn-stay')"), "on", "and the device keeps what it sent")

    def test_a_manager_that_clears_the_box_itself_is_heard_too(self):
        f = self.open()
        self.assertTrue(self.checked())
        self.b.js(FILL % (json.dumps("ann"), json.dumps("Swordfish 1997"), "false", "false", json.dumps("submit")))
        self.assertTrue(self.b.wait("(document.getElementById('pn').getAttribute('aria-label') || '').indexOf('lobby') >= 0", 10))
        self.assertNotIn("KEY\tNEW", self.verbs())

    def test_a_box_kept_ticked_is_ticked_for_the_next_fill(self):
        self.open()
        self.set_stay(False)
        self.set_stay(True)
        self.assertEqual(self.form()["stored"], "on")
        self.open(fresh=False)
        self.b.js(FILL % (json.dumps("ann"), json.dumps("Swordfish 1997"), "false", "null", json.dumps("submit")))
        self.assertTrue(self.b.wait("(document.getElementById('pn').getAttribute('aria-label') || '').indexOf('lobby') >= 0", 10))
        self.assertIn("KEY\tNEW", self.verbs())

    # ---- a new account ----
    def test_the_new_account_screen_has_the_box_in_the_state_the_device_keeps(self):
        self.open()
        self.assertTrue(self.b.js(CLICK_MIRROR % json.dumps("New account")))
        self.say("Make the account")
        self.assertTrue(self.b.wait("document.querySelector('form.pn-cred') === null", 5), "the sign-in form is gone")
        self.assertIn(["C", "Stay signed in"], self.b.js(MIRROR), "checked here too")
        # it is the core's own box here, pressed like any button
        self.assertTrue(self.b.js(CLICK_MIRROR % json.dumps("Stay signed in")))
        end = time.time() + 5
        while time.time() < end and ["c", "Stay signed in"] not in self.b.js(MIRROR):
            time.sleep(0.1)
        self.assertIn(["c", "Stay signed in"], self.b.js(MIRROR))
        self.assertEqual(self.b.js("localStorage.getItem('pn-stay')"), "off")
        # and the sign-in screen has it as it was left
        self.assertTrue(self.b.js(CLICK_MIRROR % json.dumps("Sign in")))
        self.assertFalse(self.steady()["checked"])

    def test_a_new_account_asks_for_a_key_when_the_box_was_ticked_and_not_when_it_was_not(self):
        for tick in (True, False):
            self.open()
            self.set_stay(tick)
            self.assertTrue(self.b.js(CLICK_MIRROR % json.dumps("New account")))
            self.say("Make the account")
            stack.type_name(self, "dee")
            self.assertTrue(self.b.js(CLICK_MIRROR % json.dumps("Make the account")))
            self.assertTrue(self.b.wait("(document.getElementById('pn').getAttribute('aria-label') || '').indexOf('lobby') >= 0", 10), "no lobby")
            self.assertIn("REGISTER", self.verbs())
            self.assertEqual("KEY\tNEW" in self.verbs(), tick)

    # ---- phones, with and without the keyboard ----
    def test_the_box_is_in_sight_on_phones_with_and_without_the_keyboard(self):
        # a keyboard takes about 270 points of a short phone and 340 of a tall one
        for name, size in (("390x844", (390, 844)), ("390x504", (390, 504)), ("360x640", (360, 640)), ("360x370", (360, 370)), ("844x390", (844, 390))):
            f = self.open(size)
            w, h = f["inView"]
            x, y, bw, bh = f["stayBox"]
            self.assertGreaterEqual(y, 53, "%s: under the bar" % name)
            self.assertLessEqual(y + bh, h, "%s: above the bottom of the screen" % name)
            self.assertTrue(0 <= x and x + bw <= w, name)
            bx, by, bbw, bbh = f["buttonBox"]
            self.assertLessEqual(by + bbh, h, "%s: the button is in sight too" % name)
            for part in ("userBox", "passBox"):
                self.assertLessEqual(f[part][1] + f[part][3], h, "%s %s" % (name, part))
            self.assertGreaterEqual(bh, 44, name)
            self.assertTrue(self.checked(), name)
            self.assertTrue(self.drawn_on(), name)
            self.click_stay()
            self.assertFalse(self.checked(), name)
            self.assertFalse(self.drawn_on(), name)
            self.shot("signin-" + name)

    def test_an_error_message_keeps_the_box_and_the_message_in_sight_on_a_short_screen(self):
        self.open((360, 370))
        # a name with a space is refused by the page, with a message under the button
        self.b.js(FILL % (json.dumps("an name"), json.dumps("x"), "false", "null", json.dumps("submit")))
        self.assertTrue(self.b.wait(RED, 5), "the message is drawn")
        f = self.form()
        self.assertLessEqual(f["buttonBox"][1] + f["buttonBox"][3], f["inView"][1])
        self.assertLess(self.b.js(RED_BOTTOM), f["inView"][1] * 2 - 3, "the message ends above the bottom edge")
        self.shot("signin-360x370-message")


@unittest.skipUnless(stack.SERVER and os.path.isdir(stack.SERVER), "PARLORNET_SERVER is not set")
@unittest.skipUnless(sys.version_info >= (3, 13), "the server's extension channel needs Python 3.13")
@unittest.skipUnless(os.path.exists(os.path.join(WEB, "play.wasm")), "no build (tools/build.sh)")
@unittest.skipUnless(CHROME, "no Chrome or Chromium")
class SignInServer(Pages, unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        stack.up(cls)
        cls.n = 0

    @classmethod
    def tearDownClass(cls):
        stack.down(cls)

    def url(self):
        return "http://127.0.0.1:%d/play/" % self.port

    def start(self, size=(390, 844)):
        b = self.b
        b.size(size[0], size[1], scale=1, mobile=True)
        b.call("Network.clearBrowserCookies")
        b.open(self.url())
        b.wait("typeof Module !== 'undefined' && document.getElementById('pn').width > 0")
        b.js("localStorage.clear(); true")
        b.call("Page.addScriptToEvaluateOnNewDocument", source=stack_record())
        b.open(self.url())
        return self.steady()

    def keys(self):
        return [c for c in self.b.call("Network.getCookies", urls=[self.url()])["cookies"] if c["name"] == "pnplaykey"]

    def lobby(self, secs=20):
        self.assertTrue(self.b.wait("(document.getElementById('pn').getAttribute('aria-label') || '').indexOf('lobby') >= 0", secs), "no lobby")

    def name(self):
        SignInServer.n += 1
        return "si%d%d" % (int(time.time()) % 100000, SignInServer.n)

    def make_account(self, name, password, stay):
        """A new account through the page: its New account tab, then the name and the password twice."""
        b = self.b
        self.start()
        self.set_stay(stay)
        self.say("New account")
        self.assertTrue(b.js(CLICK_MIRROR % json.dumps("New account")))
        self.say("Make the account")
        stack.type_name(self, name)
        self.assertTrue(b.js(CLICK_MIRROR % json.dumps("Make the account")))
        time.sleep(0.5)
        self.cred(None, password)
        time.sleep(0.5)
        self.cred(None, password)
        self.lobby()

    def cred(self, name, secret):
        end = time.time() + 10
        script = """(function (n, p) {
          var f = document.querySelector('form.pn-cred');
          if (!f) return 0;
          var u = f.querySelector('input[name=username]'), s = f.querySelector('input[type=password]');
          if (n !== null) u.value = n;
          if (p !== null) s.value = p;
          f.requestSubmit();
          return 1;
        })(%s, %s)""" % (json.dumps(name), json.dumps(secret))
        while time.time() < end:
            if self.b.js(script):
                return
            time.sleep(0.2)
        self.fail("no sign-in form")

    def sign_out(self):
        end = time.time() + 10
        while time.time() < end:
            if self.b.js(CLICK_MIRROR % json.dumps("Sign out")):
                break
            time.sleep(0.2)
        self.assertTrue(self.b.wait("(document.getElementById('pn').getAttribute('aria-label') || '').indexOf('Sign in') >= 0", 10))

    def account(self, password="Correct Horse 42"):
        name = self.name()
        self.make_account(name, password, False)
        self.sign_out()
        return name, password

    def test_a_manager_fill_with_the_box_checked_saves_the_key(self):
        name, password = self.account()
        self.start()
        self.assertEqual(self.keys(), [])
        self.assertTrue(self.checked(), "it starts checked")
        self.b.js(FILL % (json.dumps(name), json.dumps(password), "false", "null", json.dumps("submit")))
        self.lobby()
        self.assertTrue(self.b.wait("window.__out.some(function (l) { return l.indexOf('KEY\\tNEW') === 0; })", 10), "no KEY NEW")
        end = time.time() + 10
        while time.time() < end and not self.keys():
            time.sleep(0.2)
        self.assertEqual(len(self.keys()), 1, "the key's cookie is set")
        self.assertTrue(self.keys()[0]["httpOnly"])
        self.assertTrue(self.keys()[0]["value"].startswith(name + "."))

    def test_a_manager_fill_with_the_box_clear_saves_no_key(self):
        name, password = self.account()
        self.start()
        self.set_stay(False)
        self.b.js(FILL % (json.dumps(name), json.dumps(password), "true", "null", json.dumps("button")))
        self.lobby()
        time.sleep(1)
        self.assertEqual(self.keys(), [])
        self.assertFalse(any(l.startswith("KEY\t") for l in self.b.js("window.__out")))

    def test_a_manager_that_ticks_the_box_with_no_event_saves_the_key(self):
        name, password = self.account()
        self.start()
        self.set_stay(False)
        self.b.js(FILL % (json.dumps(name), json.dumps(password), "false", "true", json.dumps("submit")))
        self.lobby()
        end = time.time() + 10
        while time.time() < end and not self.keys():
            time.sleep(0.2)
        self.assertEqual(len(self.keys()), 1)

    def test_the_box_cleared_at_the_last_visit_stays_clear_for_the_next_fill(self):
        name, password = self.account()
        self.start()
        self.click_stay()
        self.b.open(self.url())
        self.assertFalse(self.steady()["checked"], "the player's choice wins over the start")
        self.b.js(FILL % (json.dumps(name), json.dumps(password), "false", "null", json.dumps("submit")))
        self.lobby()
        time.sleep(1)
        self.assertEqual(self.keys(), [])

    def test_the_box_kept_from_the_last_visit_is_used_by_the_next_fill(self):
        name, password = self.account()
        self.start()
        self.set_stay(False)
        self.set_stay(True)
        self.b.open(self.url())
        self.assertTrue(self.steady()["checked"])
        self.b.js(FILL % (json.dumps(name), json.dumps(password), "false", "null", json.dumps("submit")))
        self.lobby()
        end = time.time() + 10
        while time.time() < end and not self.keys():
            time.sleep(0.2)
        self.assertEqual(len(self.keys()), 1)

    def test_a_new_account_with_the_box_ticked_saves_the_key(self):
        name = self.name()
        self.make_account(name, "Correct Horse 42", True)
        end = time.time() + 10
        while time.time() < end and not self.keys():
            time.sleep(0.2)
        self.assertEqual(len(self.keys()), 1, "the key's cookie is set after the account is made")

    def test_a_new_account_with_the_box_clear_saves_no_key(self):
        self.make_account(self.name(), "Correct Horse 42", False)
        time.sleep(1)
        self.assertEqual(self.keys(), [])


def stack_record():
    """Every line the page sends over its WebSocket, kept in window.__out."""
    return """(function () {
      var send = WebSocket.prototype.send;
      window.__out = [];
      WebSocket.prototype.send = function (d) { window.__out.push(d); return send.call(this, d); };
    })();"""


if __name__ == "__main__":
    unittest.main()
