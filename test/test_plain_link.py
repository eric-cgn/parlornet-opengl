"""The link for screen reader users (web/index.html): the plain web pages are the accessible version, and Play is not
offered as accessible, so the page's first focusable element is a link to them, and the canvas's name says so. This
reads the page's source and needs no build. test_web.py checks the same in a browser."""
import os
import unittest
from html.parser import HTMLParser

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SENTENCE = "Using a screen reader? The plain web pages are the accessible version."
FOCUSABLE = {"a": lambda a: "href" in a, "button": lambda a: True, "input": lambda a: a.get("type") != "hidden",
             "select": lambda a: True, "textarea": lambda a: True}


class Page(HTMLParser):
    """The body's elements that the keyboard reaches, in order, and the text of the first link."""

    def __init__(self):
        super().__init__()
        self.focusable = []
        self.in_body = False
        self.in_noscript = False
        self.link_text = ""
        self.in_first_link = False

    def handle_starttag(self, tag, attrs):
        a = dict(attrs)
        if tag == "body":
            self.in_body = True
        elif tag == "noscript":
            self.in_noscript = True
        if not self.in_body or self.in_noscript or "hidden" in a:
            return
        tabindex = a.get("tabindex")
        if (tag in FOCUSABLE and FOCUSABLE[tag](a) and tabindex != "-1") or (tabindex is not None and int(tabindex) >= 0):
            self.focusable.append((tag, a))
            if len(self.focusable) == 1 and tag == "a":
                self.in_first_link = True

    def handle_endtag(self, tag):
        if tag == "a":
            self.in_first_link = False
        elif tag == "noscript":
            self.in_noscript = False

    def handle_data(self, data):
        if self.in_first_link:
            self.link_text += data


class PlainLink(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        with open(os.path.join(ROOT, "web", "index.html"), encoding="utf-8") as f:
            cls.source = f.read()
        cls.page = Page()
        cls.page.feed(cls.source)

    def test_the_link_is_first_in_the_tab_order(self):
        first = self.page.focusable[0]
        self.assertEqual(first[0], "a")
        self.assertEqual(first[1].get("id"), "pn-skip")
        self.assertEqual(self.page.focusable[1][1].get("id"), "pn", "the canvas comes next")

    def test_the_link_has_a_target_and_says_what_it_is(self):
        href = self.page.focusable[0][1].get("href")
        self.assertEqual(href, "/welcome.htm", "without the parlor's address it goes to the same host's welcome page")
        self.assertEqual(self.page.link_text, SENTENCE)

    def test_the_canvas_name_says_the_same(self):
        canvas = self.page.focusable[1][1]
        self.assertIn("The plain web pages are the accessible version.", canvas.get("aria-label"))
        self.assertIn("The plain web pages are the accessible version.", self.read("web", "pn_web.js"),
                      "and the labels the program gives it keep the sentence")

    def test_the_script_points_the_link_at_the_parlors_address(self):
        js = self.read("web", "pn_web.js")
        self.assertRegex(js, r'getElementById\("pn-skip"\)')
        self.assertRegex(js, r'skip\.href = classic \+ "welcome\.htm"')

    def test_the_link_is_off_screen_until_it_has_the_focus(self):
        css = self.read("web", "play.css")
        self.assertRegex(css, r"\.pn-skip \{[^}]*left: -9999px")
        self.assertRegex(css, r"\.pn-skip:focus \{[^}]*left: calc\(8px")
        self.assertNotRegex(css, r"\.pn-skip \{[^}]*display: none")

    def read(self, *p):
        with open(os.path.join(ROOT, *p), encoding="utf-8") as f:
            return f.read()


if __name__ == "__main__":
    unittest.main()
