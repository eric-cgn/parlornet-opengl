"""The service worker (web/sw.js): the words of each kind of notification, from the message the parlor's Play
extension sends (adapters/playpush.py in the server's repository). Run in Node, when it is installed."""
import json
import os
import shutil
import subprocess
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


@unittest.skipUnless(shutil.which("node"), "Node is not installed")
class ServiceWorker(unittest.TestCase):
    def words(self, *messages):
        js = ("const vm = require('vm'), fs = require('fs'), ctx = {self: {addEventListener() {}}};\n"
              "vm.runInNewContext(fs.readFileSync(%s, 'utf8'), ctx);\n"
              "console.log(JSON.stringify(%s.map(ctx.words)));"
              % (json.dumps(os.path.join(ROOT, "web", "sw.js")), json.dumps(list(messages))))
        out = subprocess.run(["node", "-e", js], capture_output=True, text=True, timeout=30)
        self.assertEqual(out.returncode, 0, out.stderr)
        return json.loads(out.stdout)

    def test_each_kind(self):
        self.assertEqual(self.words({"k": "turn", "t": "12", "g": "Reversi", "w": "bob"},
                                    {"k": "end", "t": "12", "g": "Reversi", "w": "bob"},
                                    {"k": "turn", "t": "3"}), [
            {"title": "Your turn in Reversi", "body": "You are playing against bob at table 12."},
            {"title": "Your Reversi game has ended", "body": "You played against bob at table 12."},
            {"title": "Your turn in a game", "body": "This is table 3."}])

    def test_a_join_says_with_what(self):
        """A join's body says what the player plays with, when the message carries it."""
        self.assertEqual(self.words({"k": "join", "t": "12", "g": "Reversi", "w": "bob", "v": "with Lynx 2.8.9"},
                                    {"k": "join", "t": "12", "g": "Reversi", "w": "bob"}), [
            {"title": "bob sat down at your Reversi table", "body": "They are playing with Lynx 2.8.9 at table 12."},
            {"title": "bob sat down at your Reversi table", "body": "This is table 12."}])


if __name__ == "__main__":
    unittest.main()
