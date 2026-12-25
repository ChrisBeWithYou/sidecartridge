#!/usr/bin/env python3
"""Tests of the build's own checks, the loop search and the listening files. No network,
no originals.

Run: python -I tools/samplegen/test_process.py        (needs numpy)
"""

from __future__ import annotations

import contextlib
import copy
import io
import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))

import numpy as np  # noqa: E402

import listen  # noqa: E402
import process  # noqa: E402
import sgaudio as au  # noqa: E402
import sgcommon as sg  # noqa: E402


class CheckAgainst(unittest.TestCase):
    """process.py --check, on a small tree instead of a build."""

    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.files = {f"{sg.DATA_DIR.as_posix()}/sc_smp_a.c": b"data",
                      f"{sg.LICENCES_DIR.as_posix()}/a-set/LICENSE": b"text"}
        for rel, data in self.files.items():
            self.put(rel, data)

    def put(self, rel: str, data: bytes) -> None:
        p = self.root / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_bytes(data)

    def bad(self) -> int:
        with contextlib.redirect_stdout(io.StringIO()):
            return process.check_against(self.files, self.root)

    def test_the_same_tree_matches(self):
        self.assertEqual(self.bad(), 0)

    def test_files_left_over_are_differences(self):
        self.put(f"{sg.DATA_DIR.as_posix()}/README.md", b"not generated")
        self.assertEqual(self.bad(), 0)
        self.put(f"{sg.DATA_DIR.as_posix()}/sc_smp_old.c", b"data")
        self.assertEqual(self.bad(), 1)
        self.put(f"{sg.LICENCES_DIR.as_posix()}/old-set/LICENSE", b"text")
        self.assertEqual(self.bad(), 2)



    def test_another_download_day_does_not_hide_an_edit_of_the_markdown(self):
        man = sg.read_json(sg.ROOT / sg.MANIFEST_JSON)
        json_rel, md_rel = sg.MANIFEST_JSON.as_posix(), sg.MANIFEST_MD.as_posix()

        def text(m: dict) -> bytes:
            return process.manifest_markdown(m).encode("utf-8")

        sg.write_json(self.root / json_rel, man)
        self.put(md_rel, text(man))
        fresh = copy.deepcopy(man)
        for r in fresh["samples"]:
            r["date_downloaded"] = "2001-02-03"
        self.files[json_rel] = json.dumps(fresh).encode("utf-8")
        self.files[md_rel] = text(fresh)
        self.assertEqual(self.bad(), 0)
        count = f"{len(man['samples'])} samples".encode()
        self.assertIn(count, text(man))
        self.put(md_rel, text(man).replace(count, b"999 samples"))
        self.assertEqual(self.bad(), 1)




class LoopSearch(unittest.TestCase):
    def find(self, period: float, tol: float) -> dict:
        x = np.sin(2 * np.pi * np.arange(48000) / 1000.0)
        return au.find_loop(x, 48000, 0, 0.3, 0.09375, 0.01, 0.01, 3, tol, period)     # 4500 samples

    def test_a_length_between_two_whole_numbers_of_periods_is_refused(self):
        with self.assertRaisesRegex(ValueError, "whole number of periods"):
            self.find(1000.0, 0.001)

    def test_a_whole_number_of_periods_in_reach_is_found(self):
        self.assertAlmostEqual(self.find(1000.0, 0.15)["length"] / 1000.0 % 1.0, 0.0, places=2)
        self.assertTrue(4490 < self.find(0.0, 0.001)["length"] < 4510)      # no period, no constraint


class HeldSources(unittest.TestCase):
    def run_main(self, out_root: Path) -> str:
        """What process.py --allow-held stops with; the empty cache stops it at the latest."""
        with tempfile.TemporaryDirectory() as cache:
            argv = ["process.py", "--allow-held", "--cache", cache, "--out-root", str(out_root)]
            err = io.StringIO()
            with mock.patch.object(sys, "argv", argv), contextlib.redirect_stderr(err), \
                    self.assertRaises(SystemExit):
                process.main()
            return err.getvalue()

    def test_no_output_root_inside_the_repository(self):
        for root in (sg.ROOT, sg.ROOT / "held-preview", sg.ROOT / "build" / "x", sg.ROOT / "tools" / ".."):
            self.assertIn("outside the repository", self.run_main(root))

    def test_an_output_root_elsewhere_is_accepted(self):
        for root in (Path(tempfile.gettempdir()) / "held-preview", sg.ROOT.parent / (sg.ROOT.name + "-held")):
            self.assertIn("has not passed the licence gate", self.run_main(root))




class Listen(unittest.TestCase):
    """Which A/B files listen.py makes; the rendering itself is left out."""

    def run_main(self, cache: Path, *more: str) -> tuple[list[str], str]:
        asked, out = [], io.StringIO()

        def render_ab(zone, *_):
            asked.append(zone["id"])
            return "ab.wav"

        argv = ["listen.py", "--out", str(cache / "out"), "--cache", str(cache), *more]
        with mock.patch.object(sys, "argv", argv), contextlib.redirect_stdout(out), \
                mock.patch.object(listen, "render_instrument", lambda *_: []), \
                mock.patch.object(listen.codec, "decode", lambda _: ([], False)), \
                mock.patch.object(listen, "render_ab", render_ab):
            self.assertEqual(listen.main(), 0)
        return asked, out.getvalue()

    def test_default_comparisons_without_their_original_are_left_out(self):
        rows = {r["id"]: r for r in sg.read_json(sg.ROOT / sg.MANIFEST_JSON)["samples"]}
        have, *lack = listen.DEFAULT_AB
        with tempfile.TemporaryDirectory() as d:
            row = rows[have]
            place = Path(d) / row["source_id"]
            (place / "files").mkdir(parents=True)
            (place / "files" / "a.wav").write_bytes(b"x")
            sg.write_json(place / "fetch-log.json", {"files": {row["sha256_original"]: {"path": "a.wav"}}})
            asked, said = self.run_main(Path(d))
            self.assertEqual(asked, [have])
            for zid in lack:
                self.assertIn(f"{zid}: its original is not in the cache", said)
            self.assertNotIn(f"{have}: its original", said)
            # what is asked for by name is always tried, and render_ab says what is wrong
            self.assertEqual(self.run_main(Path(d), "--ab", *lack)[0], lack)


if __name__ == "__main__":
    unittest.main()
