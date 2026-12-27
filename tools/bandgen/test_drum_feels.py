"""Tests of the checks in drum_feels.py, on made-up data: python tools/bandgen/test_drum_feels.py
Standard library only."""

import unittest

import drum_feels as df
import written_fills as wf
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


class Parts(unittest.TestCase):
    """What a feel brings beside its patterns, and the notes that are held under it."""
    COMP = {"a": {}, "b": {}, "guitar": {"category": "drop"}, "block": {"parallel": True}}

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
                    {"second": {"comp": ["guitar"] * 3, "level": 60}},
                    {"second": {"comp": ["block"] * 3, "level": 60}}, {"second": {"comp": ["b"] * 3, "level": 150}},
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



class Rolls(unittest.TestCase):
    @staticmethod
    def groove(**lane):
        rep = df.Report()
        kick = {"lane": "kick", "div": 4, "pat": "n... .... n... ...."}
        hat = {"lane": "time", "div": 4, "pat": "n.n.n.n.n.n.n.n.", **lane}
        g = df.expand("r", {"div": 4, "bars": 1, "lanes": [kick, hat]}, {}, rep)
        for tier in range(3):
            rep.errors += df.check_rolls(g, tier)
        return g, rep.errors

    def test_bytes(self):
        g, errors = self.groove(roll="4.t.............", ramp="u...............")
        self.assertEqual(errors, [])
        self.assertEqual(g.lanes[1].roll[:4], [3 | 1 << 3, 0, 5, 0])

    def test_what_does_not_divide_is_refused(self):
        for roll in "36ts":
            with self.assertRaises(df.FeelError):
                self.groove(div=3, pat="n..n..n..n..", roll=roll + "...........")

    def test_a_roll_needs_its_hit_and_its_limb(self):
        self.assertTrue(self.groove(roll=".4..............")[1])
        self.assertTrue(self.groove(ramp="u...............")[1])
        self.assertTrue(self.groove(pat="nnn.n.n.n.n.n.n.", roll="t...............")[1])
        self.assertTrue(self.groove(pat="n.n.n.n.n.n.n.nn", roll="...............s")[1])


class WrittenFills(unittest.TestCase):
    """The checks on fills a style writes, in a small groove played by one style."""
    BAR = {"beats": 4, "use": "p", "lanes": [{"lane": "hand", "div": 4, "pat": "n... a... nn.. anna"}]}
    TURN = {"beats": 1, "lanes": [{"lane": "hand", "div": 4, "pat": "nnna"}]}
    HALF = {"beats": 2, "lanes": [{"lane": "hand", "div": 4, "pat": "n.n. nnna"}]}

    @staticmethod
    def made(pool, users=("one",), names=None, swing=50, lanes=(), **more):
        rep = df.Report()
        kick = {"lane": "kick", "div": 4, "pat": "n... .... n..n ...."}
        hat = {"lane": "time", "div": 4, "pat": "n.n. n.n. n.n. n.n."}
        snare = {"lane": "hand", "div": 4, "pat": ".... a... .... a..."}
        g = df.expand("g", {"div": 4, "bars": 1, "fillEvery": [0, 8, 8], "turnBeats": [0, 1, 1],
                            "lanes": [*(lanes or (kick, snare, hat))], "fills": list(pool) if names is None else names,
                            **more}, {}, rep)
        s = df.Stage2()
        s.grooves, s.users = {"g": g}, {"g": [(u, {"swing": swing}) for u in users]}
        return wf.build(s, pool, rep), rep

    def errors(self, pool=None, **more):
        good = {"bar": self.BAR, "turn": self.TURN, "half": self.HALF}
        return self.made({**good, **(pool or {})}, **more)[1].errors

    def test_a_good_set(self):
        out, rep = self.made({"bar": self.BAR, "turn": self.TURN, "half": self.HALF})
        self.assertEqual(rep.errors, [])
        self.assertEqual(out.by_groove, {"g": [0, 1, 2]})
        lines, counts, _ = wf.tables(out, ["g"], ["kick", "snare"], lambda x: x)
        self.assertEqual(counts["SC_BAND_FILL_LANE_COUNT"], 3)
        self.assertEqual(self.errors({"hole": {"beats": 2, "energy": "low", "use": "ap"}}), [])
        self.assertEqual(self.errors({"kick out": {"beats": 4, "energy": "low", "keeps": ["hand", "time"]}}), [])

    def refused(self, fill, **more):
        said = self.errors({"x": fill}, **more)
        self.assertTrue(said, fill)
        return said

    def test_what_cannot_be_written(self):
        lane = lambda **x: [{"lane": "hand", "div": 4, "pat": "nnna", **x}]
        for bad in ({"beats": 3}, {"beats": 1, "energy": "mid"}, {"beats": 1, "use": "x"}, {"beats": 2, "use": "t"},
                    {"beats": 1, "land": "kick"}, {"beats": 1, "use": "p", "land": "crash"}, {"beats": 1, "keeps": ["foot"]},
                    {"beats": 1, "colour": 1}, {"beats": 1, "lanes": lane(pat="nnn")}, {"beats": 1, "lanes": lane(pat="nnnz")},
                    {"beats": 1, "lanes": lane(**{"from": "0000"})}, {"beats": 1, "lanes": lane(lane="shaker")},
                    {"beats": 1, "lanes": lane(), "keeps": ["hand"]},
                    {"beats": 1, "lanes": lane(lane="clap"), "keeps": ["hand"]},
                    {"beats": 1, "lanes": lane(pat="...n", roll="...t")},
                    {"beats": 1, "lanes": lane(pat="n.n.", roll="tt..")},
                    {"beats": 1, "lanes": lane(pat="nn..", roll="t...")},
                    {"beats": 1, "lanes": lane(lane="time", pat="o...", roll="2...")},
                    {"beats": 1, "lanes": lane(roll="6666")}, {"beats": 1, "lanes": lane(lane="kick", pat="nnn.")}):
            self.refused(bad)

    def test_a_flam(self):
        flam = lambda **x: {"beats": 1, "lanes": [{"lane": "hand", "div": 4, "pat": "a..a", "roll": "...f", **x}]}
        self.assertEqual(self.errors({"x": flam()}), [])
        out, _ = self.made({"bar": self.BAR, "half": self.HALF, "turn": flam()})
        self.assertEqual(out.defs[2].lanes[0].roll, [0, 0, 0, 7])
        self.assertEqual(sum(e[3] for es in out.defs[2].events().values() for e in es), 3)  # it counts as two hits
        with self.assertRaises(df.FeelError):
            self.errors({"x": flam(ramp="...u")})
        self.refused({"beats": 1, "lanes": [{"lane": "time", "div": 4, "pat": "o...", "roll": "f..."}]})

    def test_beside_the_groove(self):
        self.refused({"beats": 1, "lanes": [{"lane": "time", "div": 4, "pat": "nnnn", "base": "ride"}]})
        self.refused({"beats": 1, "keeps": ["kick", "hand", "time"]})  # the button would do nothing
        self.assertTrue(any("row" in x for x in self.refused(  # the groove's kick on 12 runs into it
            {"beats": 1, "lanes": [{"lane": "kick", "div": 4, "pat": "nn.."}]})))
        three = {"beats": 1, "lanes": [{"lane": "hand", "div": 3, "pat": "nna"}]}
        self.assertEqual(self.errors({"x": three}), [])
        self.refused(three, swing=58)

    def test_the_set(self):
        self.assertTrue(self.errors(users=("one", "other")))
        self.assertTrue(self.errors(names=["bar", "turn"]))  # half is nobody's
        self.assertTrue(self.made({"turn": self.TURN, "half": self.HALF})[1].errors)  # none for an early press
        self.assertTrue(self.made({"bar": self.BAR, "turn": self.TURN})[1].errors)  # none for fillEvery
        self.assertTrue(self.made({"bar": self.BAR, "half": self.HALF})[1].errors)  # none for turnBeats
        self.assertTrue(self.errors(turnBeats=[0, 2, 2]))
        self.assertTrue(self.errors(bars=2, fillEvery=[0, 7, 8]))
        self.assertEqual(self.errors(bars=2), [])
        self.assertTrue(self.errors({f"t{k}": self.TURN for k in range(4)}))  # seven
        self.assertTrue(self.errors({"bar 2": {**self.BAR, "use": "q"}}))

    def test_general_fills_of_older_songs(self):
        rep = df.Report()
        kick = [{"lane": "kick", "div": 4, "pat": "n... .... n... ...."}]
        g = {"div": 4, "bars": 1, "fillBank": "rock", "fillEvery": [0, 8, 8], "lanes": kick, "fills": ["x"]}
        self.assertEqual(df.expand("g", g, {}, rep).general_every, 8)
        self.assertIsNone(df.expand("g", {**g, "generalEvery": 0}, {}, rep).family)
        self.assertEqual(rep.errors, [])
        df.expand("g", {**{k: v for k, v in g.items() if k != "fills"}, "generalEvery": 4}, {}, rep)
        self.assertTrue(rep.errors)


class Shapes(unittest.TestCase):
    """Pump, swell and chords in parallel, as a style writes them."""
    @staticmethod
    def rows(effects, *feels):
        def bad(msg):
            raise ValueError(msg)
        return NewStyles.shapes({"id": "x-y", "effects": effects, "feels": list(feels)}, bad)

    def test_nothing_is_nothing(self):
        self.assertEqual(self.rows({}, {}, {}), [])

    def test_style_and_feel(self):
        rows = self.rows({"pump": {"chords": 60, "section": 70, "kicks": "four"}}, {}, {"pump": None},
                         {"swell": {"section": {"from": 20, "over": 8, "curve": "late", "turn": 60}}})
        self.assertEqual(rows, [
            "{ SC_BAND_STYLE_x_y, 1, { 0, 0, 0, 0, 0 }, 75, 0, { { 0 }, { 0 } } },",
            "{ SC_BAND_STYLE_x_y, 2, { 60, 70, 0, 0, 0 }, 75, 1, { { 0 }, { 80, 0, 8, 60, 1 } } },",
            "{ SC_BAND_STYLE_x_y, SC_BAND_NONE, { 60, 70, 0, 0, 0 }, 75, 1, { { 0 }, { 0 } } },"])

    def test_refused(self):
        for fx in ({"pump": {"drums": 5}}, {"pump": {"chords": 101}}, {"pump": {"kicks": "two"}},
                   {"swell": {"bass": {"from": 1}}}, {"swell": {"chords": {"from": 100}}},
                   {"swell": {"chords": {"from": 5, "over": 0}}}, {"swell": {"chords": {"from": 5, "to_": 1}}}):
            with self.assertRaises(ValueError):
                self.rows(fx, {})

    def test_comp_flags(self):
        comp = lambda *flags: df.short_comp("c", {"label": "C", "div": 4, "bars": 1, "flags": list(flags),
                                                  "hits": [[1, "chord", "stab", 1]]})
        self.assertTrue(comp("parallel")["parallel"])
        self.assertFalse(comp()["parallel"])
        self.assertTrue(comp("parallel", "constant")["constant"])
        for flags in (["constant"], ["sideways"]):
            with self.assertRaises(df.FeelError):
                comp(*flags)


class OneFileStyles(unittest.TestCase):
    def test_a_move_with_a_roll(self):
        bad = lambda msg: self.fail(msg)
        self.assertEqual(NewStyles.edit("drums", "g", ["hat", 15, "n", "4u"], 16, bad),
                         ["{ 42, SC_BAND_HIT_NORMAL | 11 << 3, SC_BAND_DV_HH_CLOSED }"])
        self.assertEqual(NewStyles.edit("drums", "g", ["hat", 15, "n"], 16, bad),
                         ["{ 42, SC_BAND_HIT_NORMAL, SC_BAND_DV_HH_CLOSED }"])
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
