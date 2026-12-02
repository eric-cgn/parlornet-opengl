"""A real server for the tests of the web build: a core, the Play extension that carries the protocol over a
WebSocket, and the bot, all from a checkout of the server (eric-cgn/parlornet), on ports of this
machine, with a database in a folder of its own. PARLORNET_SERVER names the checkout."""
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
import urllib.request

from browser import Browser, find_chrome, free_port

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WEB = os.path.join(ROOT, "build", "web")
SERVER = os.environ.get("PARLORNET_SERVER", "")
CHROME = find_chrome()


def wait_port(port, secs=30):
    end = time.time() + secs
    while time.time() < end:
        try:
            urllib.request.urlopen("http://127.0.0.1:%d/play/" % port, timeout=1).read()
            return
        except OSError:
            time.sleep(0.2)
    raise RuntimeError("the Play extension did not come up")


def up(cls):
    """Starts the server and a browser, and keeps the ports, the folder and the browser on the test class."""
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


def down(cls):
    """Stops what up() started."""
    cls.b.close()
    for p in cls.procs:
        p.terminate()
    for p in cls.procs:
        try:
            p.wait(10)
        except subprocess.TimeoutExpired:
            p.kill()
    shutil.rmtree(cls.dir, ignore_errors=True)


TYPE = """(function (v) {
  var i = document.getElementById('pn-text');
  if (!i) return 0;
  i.value = v;
  i.dispatchEvent(new Event('input', {bubbles: true}));
  return 1;
})(%s)"""


def type_name(cls, name, secs=10):
    """The name of a new account, typed into the core's own field (the page's text input over it), then Make the account."""
    end = time.time() + secs
    while time.time() < end:
        if cls.b.js(TYPE % json.dumps(name)):
            time.sleep(0.3)
            return
        time.sleep(0.2)
    cls.fail("no text input for the name")
