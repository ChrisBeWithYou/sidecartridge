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


class BassSlides(unittest.TestCase):
    @staticmethod
    def slide(x):
        v = {"label": "x", "div": 4, "bars": 1, "hits": [[1, 0, "", x], [5, 7, ""]]}
        return df.short_bass("x", v)["slides"][:2]

    def test_glide_and_scoop(self):
        self.assertEqual(self.slide(["glide", 1.5]), [(df.SLIDE_PREV, 6), (0, 0)])
        self.assertEqual(self.slide(["scoop", 3, 0.25]), [(-3, 1), (0, 0)])
        self.assertEqual(self.slide(["scoop", -12, 4]), [(12, 16), (0, 0)])

    def test_what_cannot_be(self):
        for x in (["glide", 0], ["glide", 0.3], ["glide", 4.25], ["glide"], ["scoop", 0, 1], ["scoop", 13, 1], ["bend", 1]):
            with self.assertRaises(df.FeelError):
                self.slide(x)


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

class Percussion(unittest.TestCase):
    CLAP, SNARE_N, TOM = ("clap", "clap", 1), ("hand", "snare", 2), ("hand", "tom_hi", 2)

    @staticmethod
    def errors(*lanes, **more):
        rep = df.Report()
        kick = {"lane": "kick", "div": 4, "pat": "n... n... n... n..."}
        g = df.expand("p", {"div": 4, "bars": 1, "plain": True, "lanes": [kick, *lanes], **more}, {}, rep)
        df.check_groove(g, 128, rep)
        return rep.errors, g

    def test_a_clap_is_a_hand(self):
        self.assertEqual(df.check_hits({0: [KICK, self.CLAP, HAT]}, df.SLOTS), [])
        self.assertEqual(df.check_hits({0: [KICK, self.CLAP, self.SNARE_N, HAT]}, df.SLOTS), [])
        self.assertTrue(df.check_hits({0: [self.CLAP, self.TOM]}, df.SLOTS))
        self.assertTrue(df.check_hits({0: [self.CLAP, HAT, CRASH]}, df.SLOTS))

    def test_the_second_player_takes_no_hand_of_the_drummer(self):
        perc = [("perc", v, 2) for v in ("clave", "cowbell", "conga_hi")]
        self.assertEqual(df.check_hits({0: [KICK, SNARE, CRASH, *perc]}, df.SLOTS), [])
        self.assertTrue(df.check_hits({0: [*perc, ("perc", "shaker", 2)]}, df.SLOTS))
        self.assertTrue(df.check_hits({0: [("perc", "conga_hi", 2), ("perc", "conga_slap", 2)]}, df.SLOTS))

    def test_congas_are_one_lane(self):
        bad, g = self.errors({"lane": "congas", "div": 4, "pat": "h.l. S.s. H.L. h.l."})
        self.assertEqual(bad, [])
        self.assertEqual({L.voice for L in g.lanes}, {"kick", "conga_hi", "conga_low", "conga_slap"})
        self.assertEqual({L.limb for L in g.lanes}, {"kick", "perc"})
        self.assertTrue(self.errors({"lane": "congas", "div": 4, "pat": "n... .... .... ...."})[0])
        self.assertTrue(self.errors({"lane": "conga_hi", "div": 4, "pat": "n... .... .... ...."})[0])

    def test_plain_grooves_may_have_it_but_no_ghosts(self):
        self.assertEqual(self.errors({"lane": "shaker", "div": 4, "pat": "nnan nnan nnan nnan"})[0], [])
        self.assertTrue(self.errors({"lane": "congas", "div": 4, "pat": "g.h. .... .... ...."})[0])

    def test_a_clave_timeline_needs_its_lane(self):
        self.assertTrue(self.errors(timeline="clave")[0])
        self.assertEqual(self.errors({"lane": "clave", "div": 4, "pat": "a..a ..a. ..a. a..."}, timeline="clave")[0], [])

    def test_four_instruments_are_too_many(self):
        lanes = [{"lane": v, "div": 4, "pat": f"{'.' * k}n{'.' * (15 - k)}"}
                 for k, v in enumerate(("shaker", "tambourine", "cowbell", "clave"))]
        self.assertEqual(self.errors(*lanes[:3])[0], [])
        self.assertTrue(self.errors(*lanes)[0])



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
