#!/usr/bin/env python3
"""Tests of the licence gate, the cache of originals, the source list loader, the credits
and the verifier. No network.

    python -I tools/samplegen/test_gate.py
"""

from __future__ import annotations

import contextlib
import hashlib
import io
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))

import fetch  # noqa: E402
import sgcodec as codec  # noqa: E402
import sgcommon as sg  # noqa: E402
import sgcredits  # noqa: E402
import verify  # noqa: E402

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

    def test_a_page_that_is_not_shipped_is_scanned_too(self):
        src = source("cc-by-4.0", "required")
        src["licence_file"].append({"save_as": "page.html", "require": ["CC BY 4.0"]})
        texts = {"LICENSE": BY4_TEXT, "README": b"This set is in the public domain.\n",
                 "page.html": b"<p>All sets are CC BY 4.0.</p>"}
        self.assertTrue(fetch.gate(src, texts)["pass"])
        texts["page.html"] += b"<p>Attribution-<b>NonCommercial</b></p>"
        for shipped_only in (False, True):
            g = fetch.gate(src, texts, shipped_only)
            self.assertFalse(g["pass"])
            self.assertIn(("page.html", "refused condition"), [(c["file"], c.get("role")) for c in g["checks"]])

    def test_a_page_that_is_not_shipped_cannot_name_the_licence(self):
        src = source("cc-by-4.0", "required")
        src["licence_file"].append({"save_as": "page.html"})
        self.assertFalse(fetch.gate(src, {"LICENSE": b"Do what you like.\n",
                                          "README": b"This set is in the public domain.\n",
                                          "page.html": b"<p>CC BY 4.0</p>"})["pass"])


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


class Cache(unittest.TestCase):
    """An original already in the cache is skipped only while it has its hash."""
    GOOD, BAD = b"RIFF good", b"RIFF evil"     # the same size

    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.cache = Path(tmp.name) / "cache"
        self.clone = Path(tmp.name) / "clone"
        self.clone.mkdir()
        (self.clone / "LICENSE").write_bytes(CC0_TEXT)
        (self.clone / "README").write_bytes(b"This set is in the public domain.\n")
        (self.clone / "a.wav").write_bytes(self.GOOD)
        self.sha = hashlib.sha256(self.GOOD).hexdigest()
        self.log = {}
        self.assertTrue(self.take())
        self.held = self.cache / "a-set" / "files" / "a.wav"

    def take(self) -> bool:
        with contextlib.redirect_stdout(io.StringIO()):
            return fetch.from_clone("a-set", source(), [self.sha], self.clone, self.cache, self.log)

    def fetch(self, asked: list) -> bool:
        def get(url):
            asked.append(url)
            return self.GOOD
        place = {"base_url": "https://example.org/", "files": {self.sha: {"path": "a.wav"}}}
        with contextlib.redirect_stdout(io.StringIO()), mock.patch.object(fetch, "http_get", get):
            return fetch.fetch_source("a-set", source(), place, [self.sha], self.cache, self.log)

    def test_a_damaged_original_is_taken_from_the_checkout_again(self):
        for body in (self.BAD, self.GOOD[:4]):
            self.held.write_bytes(body)
            self.assertTrue(self.take())
            self.assertEqual(self.held.read_bytes(), self.GOOD)

    def test_a_damaged_original_the_checkout_lacks_is_reported(self):
        (self.clone / "a.wav").unlink()
        self.assertTrue(self.take())            # the cached one is good
        self.held.write_bytes(self.BAD)
        self.assertFalse(self.take())

    def test_a_damaged_original_is_fetched_again_and_a_good_one_is_not(self):
        asked = []
        self.assertTrue(self.fetch(asked))
        self.assertEqual(asked, [])
        self.held.write_bytes(self.BAD)
        self.assertTrue(self.fetch(asked))
        self.assertEqual(asked, ["https://example.org/a.wav"])
        self.assertEqual(self.held.read_bytes(), self.GOOD)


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
TITLE_LINE = b"- Grand Zither Mk2 v1.0"
CREDITS = {
    "asked-set": {"title": "An \"Odd\" Opus 7", "creator": "Quill Works/Ann Example, and/or Bo Sample",
                  "source_link": "https://example.org/asked",
                  "asked_file": "README", "asked_from": "Please", "asked_to": "thanks."},
    "by-set": {"title_file": "NOTES", "title_line": 3, "title_sha256": hashlib.sha256(TITLE_LINE).hexdigest(),
               "title_strip": "- ", "creator": "An Other", "creator_link": "https://example.org/other",
               "source_link": "https://example.org/by"},
}
TEXTS = {"asked-set": {"README": b"A set.\r\nPlease credit us,   \r\nwith thanks.\r\nMore.\r\n"},
         "by-set": {"NOTES": b"Sets:\r\n\r\n" + TITLE_LINE + b"\r\n- Another one\r\n"}}


class Credits(unittest.TestCase):
    def test_only_sources_with_a_credit_get_a_line(self):
        self.assertEqual(sgcredits.credited_sources(MAN), ["asked-set", "by-set"])
        lines = sgcredits.credit_lines(MAN, CREDITS, TEXTS)
        self.assertEqual(len(lines), 2)
        self.assertIn("credited at the maker's request", lines[0])
        self.assertIn("Licensed under Creative Commons Attribution 4.0 International "
                      "(https://creativecommons.org/licenses/by/4.0/)", lines[1])

    def test_a_line_has_what_the_licence_asks_for(self):
        line = sgcredits.credit_lines(MAN, CREDITS, TEXTS)[1]
        for part in ('"Grand Zither Mk2 v1.0"', "An Other", "https://example.org/other", "https://example.org/by",
                     "Changes made: 2 samples taken", "resampled to 16 to 32 kHz", "looped with a crossfade (1 of them)",
                     "re-encoded as 4-bit blocks", "Used in: Gamma, Delta."):
            self.assertIn(part, line)

    def test_a_credited_source_without_an_entry_is_an_error(self):
        with self.assertRaises(ValueError):
            sgcredits.credit_lines(MAN, {"by-set": CREDITS["by-set"]}, TEXTS)
        with self.assertRaises(ValueError):
            sgcredits.app_lines(MAN, {"asked-set": CREDITS["asked-set"]})

    def test_a_title_is_lifted_from_the_saved_text(self):
        self.assertEqual(sgcredits.title("by-set", CREDITS["by-set"], TEXTS["by-set"]), "Grand Zither Mk2 v1.0")
        self.assertEqual(sgcredits.titles(MAN, CREDITS, TEXTS),
                         {"asked-set": 'An "Odd" Opus 7', "by-set": "Grand Zither Mk2 v1.0"})

    def test_a_changed_text_fails_loudly(self):
        cred = CREDITS["by-set"]
        for body in (b"Sets:\n\n- Grand Zither Mk3 v1.0\n",          # the line changed
                     b"Sets:\n- Grand Zither Mk2 v1.0\n\n",          # the line moved
                     b"Sets:\n\n- Grand Zither Mk2 v1.0 \n",         # one more space
                     b"Sets:\n"):                                    # the line is gone
            with self.assertRaises(ValueError):
                sgcredits.title("by-set", cred, {"NOTES": body})
        with self.assertRaises(ValueError):
            sgcredits.title("by-set", cred, {})                      # the file is gone
        with self.assertRaises(ValueError):
            sgcredits.title("by-set", dict(cred, title_strip="# "), TEXTS["by-set"])

    def test_a_reference_must_be_whole_and_alone(self):
        head = '[credit.x]\ncreator = "A"\nsource_link = "https://example.org/x"\n'
        ref = 'title_file = "NOTES"\ntitle_line = 3\ntitle_sha256 = "00"\n'
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / "credits.toml"
            for body, good in ((head + ref, True), (head + 'title = "T"\n', True), (head, False),
                               (head + 'title_file = "NOTES"\n', False), (head + ref + 'title = "T"\n', False),
                               (head + 'title = ""\n', False)):
                p.write_text(body, encoding="utf-8")
                if good:
                    sgcredits.load_credits(p)
                else:
                    with self.assertRaises(ValueError):
                        sgcredits.load_credits(p)

    def test_the_programs_strings_follow_one_pattern_and_hold_no_title(self):
        lines = sgcredits.app_lines(MAN, CREDITS)
        self.assertEqual(lines, ["Samples by An Other. Licence: Creative Commons Attribution 4.0 International "
                                 "(https://creativecommons.org/licenses/by/4.0/). "
                                 "Full credit: CREDITS.md, shipped with the app."])
        names = sgcredits.titles(MAN, CREDITS, TEXTS)
        self.assertEqual(sgcredits.title_hits(sgcredits.c_source(MAN, CREDITS), MAN, names), [])

    def test_only_a_required_credit_has_a_string_in_the_program(self):
        self.assertEqual(sgcredits.credited_sources(MAN), ["asked-set", "by-set"])
        self.assertEqual(sgcredits.string_sources(MAN), ["by-set"])
        text = sgcredits.c_source(MAN, CREDITS)
        self.assertIn("/* by-set */", text)
        self.assertNotIn("asked-set", text)
        self.assertEqual(sgcredits.creator_hits(text, MAN, CREDITS), [])
        only_asked = dict(MAN, sources={k: v for k, v in MAN["sources"].items() if k != "by-set"})
        self.assertEqual(sgcredits.app_lines(only_asked, CREDITS), [])
        self.assertEqual(sgcredits.parse_c_source(sgcredits.c_source(only_asked, CREDITS)), [""])

    def test_the_creators_of_a_courtesy_credit_are_guarded(self):
        self.assertEqual(sgcredits.creator_names(CREDITS["asked-set"]),
                         ["Quill Works", "Ann Example", "Bo Sample"])
        names, guard = sgcredits.courtesy_guard(MAN, CREDITS)["asked-set"]
        self.assertEqual(names, ["Quill Works", "Ann Example", "Bo Sample"])
        self.assertEqual(guard, ["quill", "works", "example", "sample"])
        self.assertNotIn("by-set", sgcredits.courtesy_guard(MAN, CREDITS))   # a required credit names its creator
        for text in ('    "Samples by Quill Works."', "/* thanks to ann  EXAMPLE */", '"Bo Sam"\n   "ple"',
                     "int quill = 0;"):
            hits = sgcredits.creator_hits(text, MAN, CREDITS)
            self.assertTrue(hits, text)
            self.assertFalse(any(w in " ".join(hits).lower() for w in ("quill", "example", "ann", "bo s")))
        self.assertEqual(sgcredits.creator_hits("Samples by An Other. A workshop of quills.", MAN, CREDITS), [])

    def test_the_c_strings_read_back_exactly(self):
        lines = sgcredits.app_lines(MAN, CREDITS)
        text = sgcredits.c_source(MAN, CREDITS)
        self.assertEqual(sgcredits.parse_c_source(text), lines)
        self.assertTrue(all(len(row) < 120 for row in text.split("\n")))
        text.encode("ascii")

    def test_words_of_a_title_that_are_not_ours_are_guarded(self):
        names = sgcredits.titles(MAN, CREDITS, TEXTS)
        man = dict(MAN, instruments=MAN["instruments"] + [{"id": "grand_harp", "name": "Grand harp",
                                                           "source": "free-set"}])
        # "grand" is a word of ours, "mk2" is too short, "v1" and "0" too; "zither" is left
        self.assertEqual(sgcredits.guarded_words(man, names)["by-set"], ["zither"])
        self.assertEqual(sgcredits.guarded_words(MAN, names)["by-set"], ["grand", "zither"])

    def test_a_title_or_a_guarded_word_in_a_file_of_ours_is_found(self):
        names = sgcredits.titles(MAN, CREDITS, TEXTS)
        clean = '/* by-set */\n    "Samples by An Other. Licence: X."\n'
        self.assertEqual(sgcredits.title_hits(clean, MAN, names), [])
        whole = 'const char *t = "GRAND  Zither\tMk2 v1.0";'
        self.assertIn("the title of by-set", sgcredits.title_hits(whole, MAN, names))
        split = '    "A string with the Grand Zit"\n    "her Mk2 v1.0 in two pieces",\n'
        self.assertIn("the title of by-set", sgcredits.title_hits(split, MAN, names))
        one = "static int zither_gain = 3;  /* a Zither-like tone */"
        hits = sgcredits.title_hits(one, MAN, names)
        self.assertTrue(hits and all("guarded" in h for h in hits))
        self.assertEqual(sgcredits.title_hits("zithers and grandstands", MAN, names), [])
        # a report of a hit never repeats the words
        self.assertFalse(any("zither" in h.lower() for h in hits))

    def test_the_sources_own_words_are_cut_not_typed(self):
        asked = sgcredits.asked_text(CREDITS["asked-set"], TEXTS["asked-set"])
        self.assertEqual(asked, "Please credit us,\nwith thanks.")
        md = sgcredits.markdown(MAN, CREDITS, TEXTS)
        self.assertIn("```\nPlease credit us,\nwith thanks.\n```", md)
        self.assertIn("## Credit required", md)
        self.assertIn("## Credit given at the maker's request", md)
        self.assertIn("- Title: Grand Zither Mk2 v1.0\n", md)
        self.assertIn("In the program:\n\n> Samples by An Other.", md)
        self.assertEqual(md.count("In the program:"), 1)
        self.assertIn("Creator: Quill Works/Ann Example, and/or Bo Sample\n", md)
        self.assertIn("This credit is given here only; the program carries no line for it.", md)
        self.assertNotIn("Alpha", md)

    def test_words_that_are_not_in_the_text_are_an_error(self):
        bad = dict(CREDITS["asked-set"], asked_from="Kindly")
        with self.assertRaises(ValueError):
            sgcredits.asked_text(bad, TEXTS["asked-set"])

    def test_the_committed_credits_hold_no_title(self):
        credits = sgcredits.load_credits(sg.ROOT / sg.CREDITS_FILE)
        self.assertTrue(credits)
        for sid, cred in credits.items():
            self.assertNotIn("title", cred, sid)


class Verifier(unittest.TestCase):
    def test_a_licence_file_dropped_from_the_manifest_is_noticed(self):
        man = sg.read_json(sg.ROOT / sg.MANIFEST_JSON)
        rows = {r["id"]: r for r in man["samples"]}

        def errors() -> list[str]:
            rep = verify.Report()
            with contextlib.redirect_stdout(io.StringIO()):
                verify.check_provenance(rows, man, sg.ROOT, rep)
            return rep.errors

        self.assertEqual(errors(), [])
        src = man["sources"]["jazz-kit"]
        src["license_files"] = [lf for lf in src["license_files"] if lf["name"] != "LICENSE"]
        self.assertEqual(errors(), ["source jazz-kit: the licence files kept are not the ones "
                                    "the source list ships",
                                    "source jazz-kit: no saved text names Creative Commons CC0 1.0 Universal"])

    def test_what_we_make_ourselves_is_made_of_free_sources_only(self):
        def load(extra: str) -> dict:
            text = ("[source.a]\nwhat='x'\nclass='cc0'\ncredit='none'\nrevision='r'\nquote='q'\nquote_file='f'\n"
                    "licence_file=[{save_as='f'}]\n[source.b]\nwhat='x'\nclass='cc-by-3.0'\ncredit='required'\n"
                    "revision='r'\nquote='q'\nquote_file='f'\nlicence_file=[{save_as='f'}]\n"
                    "[source.ours]\nwhat='x'\nclass='own'\nrevision='1'\n" + extra)
            with tempfile.TemporaryDirectory() as d:
                p = Path(d) / "sources.toml"
                p.write_text(text, encoding="utf-8")
                return sg.load_sources(p)

        self.assertEqual(load("credit='none'\nmade_of=['a']\n")["ours"]["licence"], "own")
        for bad in ("credit='none'\nmade_of=['b']\n", "credit='none'\nmade_of=['c']\n",
                    "credit='required'\n", "credit='none'\nlicence_file=[{save_as='f'}]\n"):
            with self.assertRaises(ValueError):
                load(bad)


    def test_a_c_report_must_have_exactly_the_banks_zones(self):
        pcm = [0] * 16
        bank = {"zones": [{"id": "a", "loop_block": None}, {"id": "b", "loop_block": None}],
                "arrays": {"a": b"\0" * 9, "b": b"\0" * 9}, "instruments": [{"credit": "none"}],
                "check": {"step_q16": 65536, "frames": 4}, "credits_text": sgcredits.c_source(MAN, CREDITS)}
        text = sgcredits.parse_c_source(bank["credits_text"])
        hashes = f"16 {codec.fnv1a64(pcm):016x} {codec.fnv1a64([0] * 4):016x}"
        tail = f"total 18 18 1\ncredits {len(text)} 0 {sum(map(len, text))} 0\n"

        def errors(*zones: int) -> list[str]:
            rep = verify.Report()
            with tempfile.TemporaryDirectory() as d, contextlib.redirect_stdout(io.StringIO()):
                p = Path(d) / "ccheck.txt"
                p.write_text("".join(f"{i} {hashes}\n" for i in zones) + tail, encoding="ascii")
                verify.check_c(p, bank, {"a": pcm, "b": pcm}, rep)
            return rep.errors

        self.assertEqual(errors(0, 1), [])
        self.assertEqual(len(errors(1, 2)), 1)      # the right number of lines, zone 0 missing
        self.assertEqual(len(errors(0)), 1)
        self.assertEqual(len(errors(0, 1, 2)), 1)


if __name__ == "__main__":
    unittest.main()
