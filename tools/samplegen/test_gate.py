#!/usr/bin/env python3
"""Tests of the licence gate, the source list loader and the credits. No network.

    python -I tools/samplegen/test_gate.py
"""

from __future__ import annotations

import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import fetch  # noqa: E402
import sgcommon as sg  # noqa: E402
import sgcredits  # noqa: E402

CC0_TEXT = b"Creative Commons Legal Code\n\nCC0 1.0 Universal\n\nStatement of Purpose ...\n"
BY4_TEXT = b"Attribution 4.0 International\n\nCreative Commons Corporation is not a law firm ...\n"


def source(cls="cc0", credit="none", **more) -> dict:
    src = {"what": "a test set", "class": cls, "credit": credit, "revision": "0" * 40,
           "quote": "This set is in the public domain.", "quote_file": "README",
           "licence_file": [{"save_as": "LICENSE", "require": [], "ship": True},
                            {"save_as": "README", "ship": True}]}
    src.update(more)
    return src


def write_sources(text: str) -> Path:
    d = Path(tempfile.mkdtemp())
    p = d / "sources.toml"
    p.write_text(text, encoding="utf-8")
    return p


LIST_HEAD = '''[source.a-set]
what = "a test set"
revision = "0000000000000000000000000000000000000000"
quote = "x"
quote_file = "README"
'''
LIST_TAIL = '''  [[source.a-set.licence_file]]
  save_as = "LICENSE"
  ship = true
'''


class Gate(unittest.TestCase):
    def test_public_domain_passes(self):
        g = fetch.gate(source(), {"LICENSE": CC0_TEXT, "README": b"This set is in the public domain.\n"})
        self.assertTrue(g["pass"])
        self.assertEqual(g["class"], "cc0")

    def test_quote_must_be_in_its_file(self):
        g = fetch.gate(source(), {"LICENSE": CC0_TEXT, "README": b"A set of sounds.\n"})
        self.assertFalse(g["pass"])

    def test_quote_is_found_across_line_breaks(self):
        g = fetch.gate(source(), {"LICENSE": CC0_TEXT, "README": b"This set is in\n  the public   domain.\n"})
        self.assertTrue(g["pass"])

    def test_missing_licence_file_fails(self):
        g = fetch.gate(source(), {"README": b"This set is in the public domain.\n"})
        self.assertFalse(g["pass"])

    def test_licence_must_be_named_by_a_shipped_text(self):
        g = fetch.gate(source(), {"LICENSE": b"Do what you like.\n",
                                  "README": b"This set is in the public domain.\n"})
        self.assertFalse(g["pass"])

    def test_attribution_passes_with_its_own_text(self):
        g = fetch.gate(source("cc-by-4.0", "required"),
                       {"LICENSE": BY4_TEXT, "README": b"This set is in the public domain.\n"})
        self.assertTrue(g["pass"])

    def test_a_class_needs_its_own_licence_text(self):
        g = fetch.gate(source("cc-by-4.0", "required"),
                       {"LICENSE": CC0_TEXT, "README": b"This set is in the public domain.\n"})
        self.assertFalse(g["pass"])

    def test_refused_conditions(self):
        for words in (b"Attribution-NonCommercial 4.0", b"licensed under CC BY-SA 4.0",
                      b"Attribution-ShareAlike", b"Creative Commons Share Alike with Attribution",
                      b"Attribution-NoDerivatives", b"GNU General Public License", b"CC BY-NC"):
            readme = b"This set is in the public domain.\n" + words + b"\n"
            g = fetch.gate(source("cc-by-4.0", "required"), {"LICENSE": BY4_TEXT, "README": readme})
            self.assertFalse(g["pass"], words)
            self.assertTrue(any(c.get("role") == "refused condition" for c in g["checks"]), words)

    def test_a_grant_of_non_commercial_use_is_not_a_condition(self):
        readme = (b"This set is in the public domain.\n"
                  b"It is royalty-free for all commercial and non-commercial use.\n")
        self.assertTrue(fetch.gate(source(), {"LICENSE": CC0_TEXT, "README": readme})["pass"])

    def test_required_words(self):
        src = source()
        src["licence_file"][1]["require"] = ["no royalties"]
        texts = {"LICENSE": CC0_TEXT, "README": b"This set is in the public domain.\n"}
        self.assertFalse(fetch.gate(src, texts)["pass"])
        texts["README"] += b"There are no royalties.\n"
        self.assertTrue(fetch.gate(src, texts)["pass"])

    def test_html_is_read_as_its_visible_text(self):
        src = source(quote_file="page.html")
        src["licence_file"].append({"save_as": "page.html"})
        page = b"<html><script>var x = 'This set';</script><p>This set is <b>in the public</b> domain.</p></html>"
        self.assertTrue(fetch.gate(src, {"LICENSE": CC0_TEXT, "README": b"-", "page.html": page})["pass"])


    def test_a_checkout_has_no_web_page(self):
        src = source(quote_file="page.html")
        src["licence_file"].append({"save_as": "page.html", "require": ["public domain"]})
        texts = {"LICENSE": CC0_TEXT, "README": b"A set of sounds.\n"}
        self.assertFalse(fetch.gate(src, texts)["pass"])
        g = fetch.gate(src, texts, shipped_only=True)
        self.assertTrue(g["pass"])
        self.assertIn("scope", g)
        texts["README"] += b"Attribution-ShareAlike\n"
        self.assertFalse(fetch.gate(src, texts, shipped_only=True)["pass"])


class SourceList(unittest.TestCase):
    def test_accepted_classes(self):
        for cls, credit in (("cc0", "none"), ("cc0", "courtesy"), ("cc-by-3.0", "required"),
                            ("cc-by-4.0", "required")):
            p = write_sources(LIST_HEAD + f'class = "{cls}"\ncredit = "{credit}"\n' + LIST_TAIL)
            src = sg.load_sources(p)["a-set"]
            self.assertEqual(src["licence_url"], sg.CLASSES[cls]["url"])

    def test_other_classes_are_refused(self):
        for cls in ("cc-by-sa-4.0", "cc-by-nc-4.0", "cc-by-nd-4.0", "gpl-3.0", "permission", "unknown", ""):
            p = write_sources(LIST_HEAD + f'class = "{cls}"\ncredit = "required"\n' + LIST_TAIL)
            with self.assertRaises(ValueError, msg=cls):
                sg.load_sources(p)

    def test_attribution_cannot_go_uncredited(self):
        for credit in ("none", "courtesy"):
            p = write_sources(LIST_HEAD + f'class = "cc-by-4.0"\ncredit = "{credit}"\n' + LIST_TAIL)
            with self.assertRaises(ValueError):
                sg.load_sources(p)

    def test_names_and_addresses_do_not_belong_in_the_list(self):
        for line in ('name = "A Set"', 'origin = "https://example.org/a"', 'author = "Someone"',
                     'base_url = "https://example.org/a/"'):
            p = write_sources(LIST_HEAD + 'class = "cc0"\ncredit = "none"\n' + line + "\n" + LIST_TAIL)
            with self.assertRaises(ValueError, msg=line):
                sg.load_sources(p)
        p = write_sources(LIST_HEAD + 'class = "cc0"\ncredit = "none"\n' + LIST_TAIL
                          + '  url = "https://example.org/a/LICENSE"\n')
        with self.assertRaises(ValueError):
            sg.load_sources(p)

    def test_the_shipped_list_loads_and_names_no_address(self):
        text = (sg.ROOT / sg.SOURCES_FILE).read_text(encoding="utf-8")
        self.assertNotIn("://", text)
        sources = sg.load_sources(sg.ROOT / sg.SOURCES_FILE)
        self.assertTrue(all(s["class"] in sg.CLASSES for s in sources.values()))

    def test_the_recipe_names_originals_by_hash_only(self):
        text = (sg.ROOT / sg.RECIPE_FILE).read_text(encoding="utf-8")
        for word in ("file =", "prefix =", "://", ".wav", ".flac"):
            self.assertNotIn(word, text)
        sg.load_recipe(sg.ROOT / sg.RECIPE_FILE)


MAN = {
    "sources": {
        "free-set": {"class": "cc0", "credit": "none", "revision": "1" * 40,
                     "license_name": sg.CLASSES["cc0"]["name"], "license_url": sg.CLASSES["cc0"]["url"]},
        "asked-set": {"class": "cc0", "credit": "courtesy", "revision": "2" * 40,
                      "license_name": sg.CLASSES["cc0"]["name"], "license_url": sg.CLASSES["cc0"]["url"]},
        "by-set": {"class": "cc-by-4.0", "credit": "required", "revision": "3" * 40,
                   "license_name": sg.CLASSES["cc-by-4.0"]["name"],
                   "license_url": sg.CLASSES["cc-by-4.0"]["url"]},
    },
    "instruments": [{"id": "a", "name": "Alpha", "source": "free-set"},
                    {"id": "b", "name": "Beta", "source": "asked-set"},
                    {"id": "c", "name": "Gamma", "source": "by-set"},
                    {"id": "d", "name": "Delta", "source": "by-set"}],
    "samples": [{"source_id": "free-set", "loop_block": 3, "rate_hz": 16000.0},
                {"source_id": "asked-set", "loop_block": None, "rate_hz": 22050.0},
                {"source_id": "by-set", "loop_block": 4, "rate_hz": 16010.0},
                {"source_id": "by-set", "loop_block": None, "rate_hz": 31990.0}],
}
CREDITS = {
    "asked-set": {"title": "A \"quoted\" title", "creator": "Some One", "source_link": "https://example.org/asked",
                  "asked_file": "README", "asked_from": "Please", "asked_to": "thanks."},
    "by-set": {"title": "By Set \\ 2", "creator": "An Other", "creator_link": "https://example.org/other",
               "source_link": "https://example.org/by"},
}
TEXTS = {"asked-set": {"README": b"A set.\r\nPlease credit us,   \r\nwith thanks.\r\nMore.\r\n"}, "by-set": {}}


class Credits(unittest.TestCase):
    def test_only_sources_with_a_credit_get_a_line(self):
        self.assertEqual(sgcredits.credited_sources(MAN), ["asked-set", "by-set"])
        lines = sgcredits.credit_lines(MAN, CREDITS)
        self.assertEqual(len(lines), 2)
        self.assertIn("credited at the maker's request", lines[0])
        self.assertIn("Licensed under Creative Commons Attribution 4.0 International "
                      "(https://creativecommons.org/licenses/by/4.0/)", lines[1])

    def test_a_line_has_what_the_licence_asks_for(self):
        line = sgcredits.credit_lines(MAN, CREDITS)[1]
        for part in ('"By Set \\ 2"', "An Other", "https://example.org/other", "https://example.org/by",
                     "Changes made: 2 samples taken", "resampled to 16 to 32 kHz", "looped with a crossfade (1 of them)",
                     "re-encoded as 4-bit blocks", "Used in: Gamma, Delta."):
            self.assertIn(part, line)

    def test_a_credited_source_without_an_entry_is_an_error(self):
        with self.assertRaises(ValueError):
            sgcredits.credit_lines(MAN, {"by-set": CREDITS["by-set"]})

    def test_the_c_strings_read_back_exactly(self):
        lines = sgcredits.credit_lines(MAN, CREDITS)
        text = sgcredits.c_source(MAN, CREDITS)
        self.assertEqual(sgcredits.parse_c_source(text), lines)
        self.assertTrue(all(len(row) < 120 for row in text.split("\n")))
        text.encode("ascii")

    def test_the_sources_own_words_are_cut_not_typed(self):
        asked = sgcredits.asked_text(CREDITS["asked-set"], TEXTS["asked-set"])
        self.assertEqual(asked, "Please credit us,\nwith thanks.")
        md = sgcredits.markdown(MAN, CREDITS, TEXTS)
        self.assertIn("```\nPlease credit us,\nwith thanks.\n```", md)
        self.assertIn("## Credit required", md)
        self.assertIn("## Credit given at the maker's request", md)
        self.assertNotIn("Alpha", md)

    def test_words_that_are_not_in_the_text_are_an_error(self):
        bad = dict(CREDITS["asked-set"], asked_from="Kindly")
        with self.assertRaises(ValueError):
            sgcredits.asked_text(bad, TEXTS["asked-set"])


if __name__ == "__main__":
    unittest.main()
