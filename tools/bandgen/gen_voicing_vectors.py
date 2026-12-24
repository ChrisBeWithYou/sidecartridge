#!/usr/bin/env python3
"""Generate tests/vectors/voicing_vectors.inc: reference inputs and outputs for the band
random generator, chord tone classification and voicings.

The generated file is committed; the JSON inputs are private and not needed to build or
to run the tests. Run by hand when the reference data changes:

    python tools/bandgen/gen_voicing_vectors.py --in <folder with vectors/ and scrubbed/>

Only numbers and neutral labels are written. Exits non-zero on anything it cannot
represent. Standard library only; output is deterministic (input order is kept).
"""

from __future__ import annotations

import argparse
import json
import re
import sys
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
OUT = ROOT / "tests" / "vectors" / "voicing_vectors.inc"

MAX_NOTES = 6
# Index = sc_band_tone_kind (band_theory.h).
KINDS = ["9", "11", "13", "3rd", "b5", "5th", "#5", "7th", "dim7", "b9", "#9", "#11",
         "b13", "root"]
# Index = sc_band_target (band_tables.h).
TARGETS = ["rest", "chord", "shell", "root5", "pedal", "top"]
# sc_band_template_id by (low instrument, triad style, lift).
TEMPLATES = {(False, False, False): 0, (False, False, True): 1, (False, True, False): 2,
             (False, True, True): 3, (True, False, False): 4}


def fail(msg: str) -> None:
    sys.exit(f"gen_voicing_vectors: {msg}")


def nums(values) -> str:
    return ", ".join(str(int(v)) for v in values)


def notes(values) -> str:
    """{ count, { notes } } for an sc_band_voicing."""
    if len(values) > MAX_NOTES or any(not 0 <= v <= 127 for v in values):
        fail(f"voicing out of range: {values}")
    return "{ %d, { %s } }" % (len(values), nums(values) if values else "0")


def label(text: str) -> str:
    if not re.fullmatch(r"[A-Za-z0-9 _-]+", text):
        fail(f"unexpected label {text!r}")
    return f'"{text}"'


class Gen:
    def __init__(self, folder: Path) -> None:
        self.folder = folder
        self.formulas = self.load("scrubbed/chord_formulas.json")["data"]
        self.lines: list[str] = []
        self.counts: list[str] = []

    def load(self, rel: str) -> dict:
        path = self.folder / rel
        if not path.is_file():
            fail(f"missing input {rel}")
        return json.loads(path.read_text(encoding="utf-8"))

    def cases(self, name: str) -> list[dict]:
        return self.load(f"vectors/{name}.json")["cases"]

    def ivs(self, args: dict) -> str:
        """{ count, { intervals } }, from the quality when the case names one."""
        listed = args["intervals"]
        if "quality" in args and self.formulas[args["quality"]]["intervals"] != listed:
            fail(f"intervals of {args['quality']} differ from the formula table")
        if not 1 <= len(listed) <= MAX_NOTES:
            fail(f"bad interval count {listed}")
        return "{ %d, { %s } }" % (len(listed), nums(listed))

    def table(self, ctype: str, name: str, rows: list[str], source: str) -> None:
        self.lines += ["", f"static const {ctype} {name}[] = {{"]
        self.lines += [f"    {{ {r} }}," for r in rows]
        self.lines += ["};"]
        self.counts.append(f"{source}: {name} {len(rows)}")

    def rng(self) -> None:
        cases = self.cases("rng")
        rows = [f"{c['seed']}u, {{ {', '.join(f'{u}u' for u in c['uint32'])} }}"
                for c in cases if c["kind"] == "mulberry32"]
        self.table("vec_rng", "k_vec_rng", rows, "rng")
        skipped = Counter(c["kind"] for c in cases if c["kind"] != "mulberry32")
        for kind, n in sorted(skipped.items()):
            self.counts.append(f"rng: {kind} {n} skipped (string seeding is not in the core)")

    def voice_chord(self) -> None:
        chord, backing, classify = [], [], []
        for c in self.cases("voiceChord"):
            a = c["args"]
            head = f"{label(a['quality'])}, {a.get('rootPc', 0)}, {self.ivs(a)}"
            if c["fn"] == "voiceChord":
                o = a["opts"] or {}
                unknown = set(o) - {"voicingStyle", "maxVoices", "instrument", "bassLow",
                                    "bassHigh"}
                if unknown:
                    fail(f"unknown options {unknown}")
                low = o.get("instrument") == "bass"
                triad = o.get("voicingStyle") == "triad"
                tmpl = [o.get("bassLow", 36), o.get("bassHigh", 48),
                        14 if low else 4 if triad else 10, 50 if triad else 55, 74,
                        o.get("maxVoices", 4), triad, 0, 0]
                chord.append(f"{head}, {{ {nums(tmpl)} }}, {notes(c['output'])}")
            elif c["fn"] == "voiceBackingChord":
                key = (a["instrument"] == "bass", a["voicingStyle"] == "triad", a["lift"])
                backing.append(f"{head}, {TEMPLATES[key]}, {notes(c['output'])}")
            elif c["fn"] == "classifyChordTones":
                tones = ", ".join("{ %d, %d, %d }" % (t["pc"], KINDS.index(t["kind"]), t["rank"])
                                  for t in c["output"])
                classify.append(f"{label(a['quality'])}, {self.ivs(a)}, "
                                f"{len(c['output'])}, {{ {tones} }}")
            else:
                fail(f"unknown function {c['fn']}")
        self.table("vec_chord", "k_vec_chord", chord, "voiceChord")
        self.table("vec_backing", "k_vec_backing", backing, "voiceChord")
        self.table("vec_classify", "k_vec_classify", classify, "voiceChord")

    def voice_lead(self) -> None:
        rows = []
        for chain, c in enumerate(self.cases("voiceLeadBackingChord")):
            tid = TEMPLATES[(c["instrument"] == "bass", False, c["lift"])]
            last = None
            for i, s in enumerate(c["steps"]):
                if s["prev"] != last or (s["prev"] is None) != (i == 0):
                    fail(f"chain {c['name']!r} is not continuous")
                last = s["output"]
                rows.append(f"{label(c['name'])}, {chain}, {i}, {s['rootPc']}, {self.ivs(s)}, "
                            f"{tid}, {notes(s['output'])}")
        self.table("vec_lead", "k_vec_lead", rows, "voiceLeadBackingChord (steps)")

    def keys_pad_target(self) -> None:
        rows = [f"{label(a['quality'])}, {a['rootPc']}, {self.ivs(a)}, {a['barIdx']}, "
                f"{notes(c['output'])}"
                for c in self.cases("voiceKeysComp") for a in [c["args"]]]
        self.table("vec_keys", "k_vec_keys", rows, "voiceKeysComp")
        rows = [f"{label(a['quality'])}, {a['rootPc']}, {self.ivs(a)}, "
                f"{notes(a['compMidis'])}, {notes(c['output'])}"
                for c in self.cases("voiceBackingPad") for a in [c["args"]]]
        self.table("vec_pad", "k_vec_pad", rows, "voiceBackingPad")
        rows = [f"{label(a['step']['t'])}, {TARGETS.index(a['step']['t'])}, "
                f"{notes(a['midis'])}, {a['chord']['rootPc']}, {self.ivs(a['chord'])}, "
                f"{int(a['lift'])}, {notes(c['output'])}"
                for c in self.cases("compTargetMidis") for a in [c["args"]]]
        self.table("vec_target", "k_vec_target", rows, "compTargetMidis")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--in", dest="folder", type=Path, required=True)
    ap.add_argument("--out", type=Path, default=OUT)
    args = ap.parse_args()

    g = Gen(args.folder)
    g.rng()
    g.voice_chord()
    g.voice_lead()
    g.keys_pad_target()

    head = ["/* GENERATED by tools/bandgen/gen_voicing_vectors.py. Do not edit by hand.",
            " * Reference inputs and outputs; the row types are in tests/test_band_voicing.c. */"]
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text("\n".join(head + g.lines) + "\n", encoding="ascii", newline="\n")
    print("\n".join(g.counts))
    return 0


if __name__ == "__main__":
    sys.exit(main())
