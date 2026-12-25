#!/usr/bin/env python3
"""Tests of the build's own checks, the loop search and the listening files. No network,
no originals.

Run: python -I tools/samplegen/test_process.py        (needs numpy)
"""

from __future__ import annotations

import contextlib
import io
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import process  # noqa: E402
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


if __name__ == "__main__":
    unittest.main()
