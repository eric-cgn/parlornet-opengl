"""The web build against a real server: a core, the Play extension that carries the protocol over a WebSocket, and
the bot, all from a checkout of the server (eric-cgn/parlornet, its protocol branch). The page signs up, opens a
table of Reversi against the bot, plays the game to its end, reads a chat line and says one, and signs out. It also
checks what went over the wire. PARLORNET_SERVER names the checkout. The test is skipped without it, without the
build (tools/build.sh), without Chrome, or with a Python older than 3.13, which the server's extension channel needs."""
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
import unittest
import urllib.request

from browser import Browser, find_chrome, free_port

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WEB = os.path.join(ROOT, "build", "web")
SERVER = os.environ.get("PARLORNET_SERVER", "")
CHROME = find_chrome()

# every line the page sends and reads over its WebSocket is kept, to check what went over the wire
RECORD = """(function () {
  var send = WebSocket.prototype.send, Real = WebSocket;
  window.__out = []; window.__in = []; window.__said = [];
  WebSocket.prototype.send = function (d) { window.__out.push(d); return send.call(this, d); };
  window.WebSocket = function (u, p) { var w = new Real(u, p); w.addEventListener('message', function (e) { window.__in.push(e.data); }); return w; };
  window.WebSocket.prototype = Real.prototype;
  window.WebSocket.OPEN = Real.OPEN;
  document.addEventListener('DOMContentLoaded', function () {
    new MutationObserver(function () {
      var t = document.getElementById('pn-live').textContent;
      if (t) window.__said.push(t);
    }).observe(document.getElementById('pn-live'), {childList: true, characterData: true, subtree: true});
  });
})();"""
MIRROR = """(function () {
  var m = document.getElementById('pn-mirror');
  if (!m) return [];
  return Array.prototype.map.call(m.children, function (e) { return [e.getAttribute('data-k'), e.getAttribute('aria-label') || e.textContent]; });
})()"""
CLICK = """(function (l) {
  var m = document.getElementById('pn-mirror');
  if (!m) return 0;
  var c = Array.prototype.filter.call(m.children, function (e) { return (e.getAttribute('aria-label') || e.textContent) === l && e.tagName === 'BUTTON'; });
  if (!c.length) return 0;
  c[0].click();
  return 1;
})(%s)"""
CRED = """(function (n, p) {
  var f = document.querySelector('form.pn-cred');
  if (!f) return 0;
  var u = f.querySelector('input[name=username]'), s = f.querySelector('input[type=password]');
  if (n !== null) u.value = n;
  if (p !== null) s.value = p;
  f.requestSubmit();
  return 1;
})(%s, %s)"""
KEYS = {"ArrowLeft": 37, "ArrowUp": 38, "ArrowRight": 39, "ArrowDown": 40, "Enter": 13, "Escape": 27}


def wait_port(port, secs=30):
    end = time.time() + secs
    while time.time() < end:
        try:
            urllib.request.urlopen("http://127.0.0.1:%d/play/" % port, timeout=1).read()
            return
        except OSError:
            time.sleep(0.2)
    raise RuntimeError("the Play extension did not come up")


@unittest.skipUnless(SERVER and os.path.isdir(SERVER), "PARLORNET_SERVER is not set")
@unittest.skipUnless(sys.version_info >= (3, 13), "the server's extension channel needs Python 3.13")
@unittest.skipUnless(os.path.exists(os.path.join(WEB, "play.wasm")), "no build (tools/build.sh)")
@unittest.skipUnless(CHROME, "no Chrome or Chromium")
class Server(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.dir = tempfile.mkdtemp(prefix="pnserver")
        keys = os.path.join(cls.dir, "keys")
        env = dict(os.environ, PYTHONPATH=SERVER)
        cls.procs = []
        core, fe, cls.port = free_port(), free_port(), free_port()

        def run(*args):
            with open(os.path.join(cls.dir, args[0].split(".")[-1] + ".log"), "w") as log:
                p = subprocess.Popen([sys.executable, "-m"] + list(args), cwd=SERVER, env=env, stdout=log, stderr=subprocess.STDOUT)
            cls.procs.append(p)

        subprocess.run([sys.executable, "-m", "parlord.frontends", "--keys", keys, "add", "play", "bot"], cwd=SERVER, env=env,
                       check=True, capture_output=True)
        run("parlord", "--port", str(core), "--frontend-port", str(fe), "--keys", keys, "--admin-port", "0", "--rate", "1000",
            "--burst", "1000", "--auth", "password", "--signup", "password", "--db", os.path.join(cls.dir, "pn.db"), "--name", "test")
        time.sleep(2)
        run("adapters.playserver", "--port", str(cls.port), "--core", "127.0.0.1:%d" % fe, "--key", os.path.join(keys, "play.key"),
            "--files", WEB)
        run("bot", "--core", "127.0.0.1:%d" % fe, "--key", os.path.join(keys, "bot.key"), "--think", "0.2,0.6")
        wait_port(cls.port)
        cls.b = Browser(CHROME)

    @classmethod
    def tearDownClass(cls):
        cls.b.close()
        for p in cls.procs:
            p.terminate()
        for p in cls.procs:
            try:
                p.wait(10)
            except subprocess.TimeoutExpired:
                p.kill()
        shutil.rmtree(cls.dir, ignore_errors=True)

    # ---- driving the page through the copy of its widgets that a screen reader reaches ----
    def mirror(self):
        return self.b.js(MIRROR) or []

    def label(self):
        return self.b.js("document.getElementById('pn').getAttribute('aria-label')")

    def board(self):
        for kind, text in self.mirror():
            if kind == "g":
                return text
        return ""

    def click(self, label, secs=10):
        end = time.time() + secs
        while time.time() < end:
            if self.b.js(CLICK % json.dumps(label)):
                return
            time.sleep(0.2)
        self.fail("no button %r in %r" % (label, self.mirror()))

    def cred(self, name, secret):
        end = time.time() + 10
        while time.time() < end:
            if self.b.js(CRED % (json.dumps(name), json.dumps(secret))):
                return
            time.sleep(0.2)
        self.fail("no sign-in form")

    def until(self, test, secs, what):
        end = time.time() + secs
        while time.time() < end:
            v = test()
            if v:
                return v
            time.sleep(0.2)
        self.fail("%s; the screen says %r, the widgets %r" % (what, self.label(), self.mirror()))

    def key(self, name, focus=True):
        if focus:
            self.b.js("document.getElementById('pn').focus(); true")
        for kind in ("keyDown", "keyUp"):
            self.b.call("Input.dispatchKeyEvent", type=kind, key=name, code=name, windowsVirtualKeyCode=KEYS[name])

    def arrow(self, name, cursor):
        """One arrow key at the board. The game says where the cursor is, as "c3: empty"."""
        before = len(self.b.js("window.__said"))
        self.key(name)
        end = time.time() + 5
        while time.time() < end:
            for said in self.b.js("window.__said")[before:]:
                m = re.match(r"^([a-h])(\d+): ", said)
                if m:
                    cursor[0], cursor[1] = ord(m.group(1)) - 97, int(m.group(2)) - 1
                    return
            time.sleep(0.05)
        self.fail("the key %s was not announced" % name)

    def play_to_the_end(self):
        cursor = [4, 4]
        start = time.time()
        played = 0
        while time.time() - start < 300 and "Game over" not in self.board():
            found = re.search(r"Legal moves: ([a-z0-9, ]+)\.", self.board())
            if not found:
                time.sleep(0.4)
                continue
            before = self.board()
            move = found.group(1).split(", ")[0]
            tx, ty = ord(move[0]) - 97, int(move[1:]) - 1
            self.arrow("ArrowRight" if cursor[0] < 7 else "ArrowLeft", cursor)       # aims the cursor
            while cursor != [tx, ty]:
                if cursor[0] != tx:
                    self.arrow("ArrowRight" if cursor[0] < tx else "ArrowLeft", cursor)
                else:
                    self.arrow("ArrowDown" if cursor[1] < ty else "ArrowUp", cursor)
            self.key("Enter")
            played += 1
            # the board's words change with the move, and again when the bot has answered
            self.until(lambda: self.board() != before, 20, "the board did not change after " + move)
        self.assertIn("Game over", self.board())
        return played

    def test_a_game_against_the_bot(self):
        b = self.b
        b.size(1000, 700, scale=1)
        b.call("Page.addScriptToEvaluateOnNewDocument", source=RECORD)
        b.open("http://127.0.0.1:%d/play/" % self.port)
        self.until(lambda: any(l == "New account" for _, l in self.mirror()), 30, "the sign-in screen did not come")
        # a new account: the name, then the password twice
        name = "cy%d" % (int(time.time()) % 100000)
        password = "Correct Horse 42"
        self.click("New account")
        time.sleep(0.3)
        self.cred(name, None)
        time.sleep(0.5)
        self.cred(None, password)
        time.sleep(0.5)
        self.cred(None, password)
        self.until(lambda: "lobby" in (self.label() or ""), 20, "the lobby did not open after sign-up")
        # a table of Reversi against the bot, played to the end
        self.click("Reversi, 2 players")
        self.click("Start the table")
        self.until(lambda: "board" in self.board().lower(), 15, "the table did not open")
        self.assertGreater(self.play_to_the_end(), 5)
        # the bot's greeting is a chat line that Play read
        said = [s for s in b.js("window.__said") if " says: " in s]
        self.assertTrue(said, "no chat line was read")
        # and this player says one
        self.click("Table talk, new messages")
        time.sleep(0.5)
        self.click("Say something")
        time.sleep(0.3)
        b.js("(function () { var i = document.getElementById('pn-text'); i.value = 'Good game, bot'; "
             "i.dispatchEvent(new Event('input', {bubbles: true})); return true; })()")
        time.sleep(0.3)
        b.js("document.getElementById('pn-text').focus(); true")
        self.key("Enter", focus=False)              # Return in the text input commits the line
        self.until(lambda: any(l.startswith("CHAT\t") and l.endswith("\tGood game, bot") for l in b.js("window.__out")), 5, "no chat line was sent")
        self.key("Escape")
        time.sleep(0.2)
        self.key("Escape")
        # out of the table, and out of the parlor
        self.click("Back to the lobby")
        self.until(lambda: "lobby" in (self.label() or ""), 10, "the lobby did not open")
        self.click("Sign out")
        self.until(lambda: "SIGNOUT" in b.js("window.__out"), 5, "no SIGNOUT was sent")
        self.until(lambda: "Sign in" in (self.label() or ""), 10, "the sign-in screen did not come back")
        # what went over the wire
        out, inn = b.js("window.__out"), b.js("window.__in")
        for line in out:
            self.assertLessEqual(len(line), 127, line)
            self.assertTrue(all(32 <= ord(c) < 127 or c == "\t" for c in line), repr(line))
        verbs = {line.split("\t")[0] for line in out}
        for old in ("HELO", "USER", "REG", "AUT", "SES", "OUT", "CLI", "CAN", "LST", "VUE", "SIN", "MOV", "CHT", "TRN", "NOTE", "HND"):
            self.assertNotIn(old, verbs)
        for new in ("REGISTER", "ANSWER", "EVENTS", "MOVE", "CHAT", "IDENTIFY", "SIGNOUT", "NEW", "JOIN"):
            self.assertIn(new, verbs)
        self.assertTrue(any(l.startswith("EVENTS\t") and "\tkinds=*\tflags=MC" in l for l in out))
        self.assertTrue(any(re.match(r"MOVE\t\d+\t@\d+/\*/MC\t[a-h]\d$", l) for l in out))
        self.assertTrue(any(l.startswith("HANDLE\t") for l in inn))
        # a new browser has no session to resume, and that is the only refusal
        self.assertEqual([l.split("\t")[1] for l in inn if l.startswith("ERROR")], ["NOSESSION"])
        self.assertEqual(b.errors, [])


if __name__ == "__main__":
    unittest.main()
