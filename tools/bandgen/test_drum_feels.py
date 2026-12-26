"""Tests of the checks in drum_feels.py, on made-up data: python tools/bandgen/test_drum_feels.py
Standard library only."""

import unittest

import drum_feels as df
from new_styles import NewStyles, StyleError

SNARE, HAT = ("hand", "snare", 1), ("time", "hh_closed", 2)
CRASH, KICK = ("crash", "crash", 1), ("kick", "kick", 2)


class Hands(unittest.TestCase):
    def test_a_crash_takes_a_hand(self):
        bad = df.check_hits({0: [KICK, SNARE, HAT, CRASH]}, df.SLOTS)
        self.assertEqual(bad, ["3 hands with the crash at bar 1 slot 0"])

    def test_two_hands_pass(self):
        for hits in ([KICK, SNARE, CRASH], [KICK, HAT, CRASH], [KICK, SNARE, HAT]):
            self.assertEqual(df.check_hits({0: hits}, df.SLOTS), [])


class BassLengths(unittest.TestCase):
    @staticmethod
    def one_note(length):
        v = {"label": "x", "div": 4, "bars": 2, "hits": [[1, 0, ""]], "len": [length]}
        return df.short_bass("x", v)["lens"][0]

    def test_what_a_byte_holds_is_kept(self):
        self.assertEqual([self.one_note(x) for x in (0, 1.5, 25.5)], [0, 15, 255])

    def test_longer_is_refused(self):
        for length in (25.6, 32):
            with self.assertRaises(df.FeelError):
                self.one_note(length)


class Parts(unittest.TestCase):
    """What a feel brings beside its patterns, and the notes that are held under it."""
    COMP = {"a": {}, "b": {}, "guitar": {"category": "drop"}}

    def errors(self, **feel):
        rep = df.Report()
        df.check_parts("f", {"comp": ["a", "a", "a"], **feel}, self.COMP, rep)
        return rep.errors

    def test_what_a_feel_may_say(self):
        self.assertEqual(self.errors(), [])
        self.assertEqual(self.errors(second={"comp": [None, "b", "b"], "level": 60}, drone="fifth", drummer="out",
                                     drag={"chords": [15, 40], "bass": [0, 12]}), [])

    def test_what_it_may_not(self):
        for bad in ({"second": {"comp": ["b", None, "b"], "level": 60}}, {"second": {"comp": ["b", "b"], "level": 60}},
                    {"second": {"comp": ["b", "x", "b"], "level": 60}}, {"second": {"comp": ["b"] * 3}},
                    {"second": {"comp": ["guitar"] * 3, "level": 60}}, {"second": {"comp": ["b"] * 3, "level": 150}},
                    {"drag": {"chords": [40, 15]}}, {"drag": {"chords": [10, 61]}}, {"drag": {"drums": [1, 2]}},
                    {"drag": {"bass": [0, 0]}}, {"drone": "third"}, {"drummer": "late"}):
            self.assertTrue(self.errors(**bad), bad)

    @staticmethod
    def bass(*hits, **more):
        return df.short_bass("x", {"label": "x", "div": 4, "bars": 1, "hits": list(hits), **more})

    def test_tied_notes_and_pedals(self):
        self.bass([1, "tonic", "t"])
        self.bass([1, 0, "t"], [9, "fifth", ""])
        for bad in ([1, "third", "t"], [1, 0, "z"]):
            with self.assertRaises(df.FeelError):
                self.bass(bad)
        with self.assertRaises(df.FeelError):
            self.bass([1, 0, "t"], len=[4])
        self.assertTrue(df.is_drone({"hits": [[1, "tonic", "t"]]}))
        self.assertFalse(df.is_drone({"hits": [[1, 0, "t"], [9, 7, ""]]}))


class PlainGrooves(unittest.TestCase):
    @staticmethod
    def errors(**more):
        rep = df.Report()
        kick = {"lane": "kick", "div": 4, "pat": "n... n... n... n..."}
        g = df.expand("p", {"div": 4, "bars": 1, "plain": True, "lanes": [kick], **more}, {}, rep)
        df.check_groove(g, 128, rep)
        return rep.errors, g.marked

    def test_one_part_for_all_tiers(self):
        self.assertEqual(self.errors(), ([], False))

    def test_fills_and_ghosts_are_refused(self):
        self.assertTrue(self.errors(fillEvery=[0, 16, 8])[0])
        self.assertTrue(self.errors(lanes=[{"lane": "hand", "div": 4, "pat": ".... a..g .... a..."}])[0])


class OneFileStyles(unittest.TestCase):
    @staticmethod
    def style(**more):
        moves = [["any", [3, "-"]]] * 4 + [["end", [15, "approach", "n"]]]
        d = {"id": "made_up", "label": "Made up", "key": "A", "depth": "triad", "richness": 1, "progressions": [],
             "leadScales": [], "section": False, "plain": None, "sounds": {}, "newComp": {}, "grooves": {},
             "feels": [{"id": "default", "comp": ["a", "a", "a"], "bass": ["b", "b", "b"], "drums": "g"}],
             "effects": {"echo": [1, 2, 3, 4], "ensemble": [5, 6], "tone": [7, 8, 9, 10], "room": [1, 1, 1, 1, 1],
                         "width": 50},
             "newBass": {"b": {"div": 4, "bars": 1, "hits": [[1, 0, "a"]]}}, "moves": {"bass": {"b": moves}}}
        n = NewStyles(None)
        n.add("made_up", {**d, **more})
        return n

    def test_what_it_becomes(self):
        n = self.style()
        self.assertEqual(sorted(n.recipes), [f"made_up:default:{t}" for t in ("full", "groove", "sparse")])
        text = n.header()
        self.assertIn("[SC_BAND_STYLE_made_up] = { 7, 8, 9, 10 },", text)
        self.assertIn("{ SC_BAND_BASS_b, END, 1, { { 14, APPR, 1 } } },", text)

    def test_a_pattern_without_moves_is_refused(self):
        for moves in ({}, {"bass": {"b": [["any", [1, "-"]]] * 5}}, {"bass": {"x": []}}):
            with self.assertRaises(StyleError):
                self.style(moves=moves)

    def test_a_missing_part_is_refused(self):
        with self.assertRaises(StyleError):
            self.style(key="Bb")
        with self.assertRaises(StyleError):
            self.style(tempo=120)


if __name__ == "__main__":
    unittest.main()
