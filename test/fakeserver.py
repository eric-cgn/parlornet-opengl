"""A parlor of canned answers for the tests that open a table in the built page. The page's WebSocket is replaced
before the page runs, so nothing leaves the browser. Each request line gets a fixed answer, and a table of any game
opens with the board a test gives it, with the player ann to move against the bot."""
import json

FAKE = """(function () {
  var S = %s, real = window.WebSocket;
  window.__sent = [];
  window.__extra = [];
  window.__frames = 0;
  var raf = window.requestAnimationFrame.bind(window);
  window.requestAnimationFrame = function (f) { window.__frames++; return raf(f); };
  // a line of table talk that the next EVENTS request brings, said by the bot
  window.__chat = function (text) {
    var seq = (window.__extra.length ? window.__extra[window.__extra.length - 1].seq : S.seq) + 1;
    window.__extra.push({seq: seq, line: 'EVENT\\t7\\t' + seq + '\\tCHAT\\t1\\t' + text});
  };
  function Fake(url, proto) {
    var me = this;
    me.readyState = 0;
    me.send = function (line) {
      window.__sent.push(line);
      var f = line.split('\\t'), v = f[0], out = null;
      if (v === 'IDENTIFY') out = 'OK';
      else if (v === 'GET') out = (f[1] === 'motd' ? S.motd : '') + 'OK';
      else if (v === 'SESSION') out = 'ERROR\\tNOSESSION\\tno session';
      else if (v === 'SIGNIN') out = 'ASK\\tpassword\\tPassword\\tsecret\\tcred';
      else if (v === 'ANSWER') out = 'HANDLE\\tabc\\nOK\\t-';
      else if (v === 'KEY') out = 'HANDLE\\tdef\\nOK\\tAAAAAAAAAAAAAAAAAAAAAA';
      else if (v === 'GAMES') out = S.games + '\\nOK';
      else if (v === 'TIME') out = 'TIME\\t5\\t2026-11-24T21:05:33Z\\tleft=unl\\nOK';
      else if (v === 'LIST' && f[1] === 'table=7') out = S.table + '\\nOK';
      else if (v === 'CHATMODE') out = 'CHATMODE\\tMODE\\topen\\nOK\\t0';
      else if (v === 'EVENTS') {
        var from = +f[2], seq = S.seq, body = f[2] === '0' ? S.events : '';
        window.__extra.forEach(function (e) { if (e.seq > from) { body += e.line + '\\n'; seq = e.seq; } });
        out = body + 'OK\\t' + seq;
      }
      else out = 'OK';
      setTimeout(function () { me.onmessage && me.onmessage({data: out}); }, 0);
    };
    me.close = function () { me.readyState = 3; me.onclose && me.onclose({}); };
    setTimeout(function () {
      me.readyState = 1;
      me.onopen && me.onopen({});
      setTimeout(function () { me.onmessage && me.onmessage({data: 'PARLORNET/1\\ttest\\tAUTH=password\\tSIGNUP=password\\tLABEL=Your name'}); }, 0);
    }, 0);
  }
  Fake.OPEN = 1;
  window.WebSocket = Fake;
})();"""

GAMES = ("GAME\tbackgammon/1\tstandard\tBackgammon\t2\t2\t\nGAME\treversi/1\tstandard\tReversi\t2\t2\t\n"
         "GAME\tgridwords/1\tstandard\tGrid Words\t2\t2\t\nGAME\tcannonfire/1\tstandard\tCannon Fire\t2\t2\t\n"
         "GAME\trummytile/1\tstandard\tRummy Tile Classic\t2\t4\t\n")


def tabify(body):
    """A board written with spaces, as the server's docs show it, with a TAB between fields. The text of an S line is one field."""
    out = []
    for line in body.strip("\n").split("\n"):
        f = line.split(" ", 1 if line.startswith("S ") else 99)
        out.append("\t".join(f))
    return out


def script(key, body, seats=2, motd=None):
    """The answers for one table of the game: its board, and a seat for ann with the move."""
    lines = tabify(body)
    names = ["ann", "bot", "bot1", "bot2"][:seats]
    ev = ["EVENT\t7\t%d\tJOIN\t%d\t%s" % (i + 1, i, name) for i, name in enumerate(names)]
    n = len(ev)
    ev += ["EVENT\t7\t%d\tSTART" % (n + 1), "EVENT\t7\t%d\tNEXT\t0" % (n + 2), "EVENT\t7\t%d\tBOARD\t%d" % (n + 3, len(lines))] + lines
    return {"games": GAMES.rstrip("\n"), "seq": n + 3, "motd": "".join("TEXT\t%s\n" % line for line in motd or []), "events": "\n".join(ev) + "\n",
            "table": "TABLE\t7\t%s\tstandard\t%d/%d\tplaying\t%s\tturn=86400\tbot=1" % (key, seats, seats, ",".join(names))}


def install(browser, key, body, seats=2, motd=None):
    """Puts the parlor in the pages the browser opens next, with a message of the day when it has lines. Returns what remove() takes."""
    return browser.call("Page.addScriptToEvaluateOnNewDocument", source=FAKE % json.dumps(script(key, body, seats, motd)))["identifier"]


def remove(browser, ident):
    browser.call("Page.removeScriptToEvaluateOnNewDocument", identifier=ident)
