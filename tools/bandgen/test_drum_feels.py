"""Tests of the checks in drum_feels.py, on made-up data: python tools/bandgen/test_drum_feels.py
Standard library only."""

import unittest

import drum_feels as df

SNARE, HAT = ("hand", "snare", 1), ("time", "hh_closed", 2)
CRASH, KICK = ("crash", "crash", 1), ("kick", "kick", 2)


class Hands(unittest.TestCase):
    def test_a_crash_takes_a_hand(self):
        bad = df.check_hits({0: [KICK, SNARE, HAT, CRASH]}, df.SLOTS)
        self.assertEqual(bad, ["3 hands with the crash at bar 1 slot 0"])

    def test_two_hands_pass(self):
        for hits in ([KICK, SNARE, CRASH], [KICK, HAT, CRASH], [KICK, SNARE, HAT]):
            self.assertEqual(df.check_hits({0: hits}, df.SLOTS), [])


if __name__ == "__main__":
    unittest.main()
