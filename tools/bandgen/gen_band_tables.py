#!/usr/bin/env python3
"""Generate the band tables (core/src/band_tables.c and band_tables.h) from the
scrubbed band data (JSON).

The generated C files are committed; the JSON inputs live in a gitignored private
folder and are not needed to build. This tool never runs as part of the build. Run it
by hand when the data changes:

    python tools/bandgen/gen_band_tables.py --in <folder with the scrubbed JSON tables>

It prints a summary of every table (counts and bytes) and exits non-zero if the input
is missing a table, refers to an unknown id, or holds a value the encoding cannot
represent. Standard library only. Output is deterministic (input order is kept).

The drummer's second stage is optional: with feels.json and fills.json in the folder given
by --feels (or in the --in folder) the tables also hold more feels per style, their grooves,
comps and bass figures, and the density tiers of every hit. All of it goes after today's
entries, because songs store indexes. Without the two files the output does not change.
drum_feels.py expands and checks them; an error there stops the tool, and --check prints
what every limb plays per groove and tier.

Styles after the first 31 come from the folder given by --styles, one file each (new_styles.py says
what is in one). They need the second stage, and they too go after everything else. Those runs also
print the counts at the top of tests/test_band_tables.c.

Encodings (see band_tables.h for the C side):
  comp step   1 byte:  bits 0-3 target (0 = rest), bits 4-6 articulation, bit 7 accent
  bass step   2 bytes: int8 semitones above the chord root, flags (present, accent,
              ghost, hold); flags 0 = rest
  progression 4 bytes per chord: the chord slot bytes, relative to the song key, read
              in the progression's suggested mode
  rhythm cell onset durations in ticks at 960 per quarter
  drum step   1 byte:  0 rest, 1 accent, 2 normal, 3 ghost, 4 feathered; with the second
              stage bits 3-4 are the first tier it plays in and 5-7 the kick's lock
"""

from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path

import drum_feels
import written_fills
from new_styles import ARP_TARGET, NewStyles, StyleError

ROOT = Path(__file__).resolve().parent.parent.parent
OUT_C = ROOT / "core" / "src" / "band_tables.c"
OUT_H = ROOT / "core" / "src" / "band_tables.h"
OUT_NEW = ROOT / "core" / "src" / "band_new_styles.h"

PPQ = 960

# ---- enums shared with the header -------------------------------------------------

COMP_TARGETS = ["rest", "chord", "shell", "root5", "pedal", "top", "drone",
                "deg_root", "deg_third", "deg_fifth", "low", "mid", "low2", "pair"]
ARTICS = ["stab", "chug", "sus", "ring", "chuck", "cut", "long"]
OWN_ARTIC_PCT = {"cut": 100, "long": 250}  # of a step; not in the private table
CATEGORIES = ["keys_or_synth", "placement_only", "drop"]
BASS_KINDS = {"pattern": 0}
BASS_GENERATORS = {"walking": 1, "soul_counterline": 2}
DEPTHS = ["triad", "seventh", "ninth"]
OVERRIDES = ["auto", "5", "5oct", "dom7"]
SWINGS = ["straight", "swing", "shuffle"]
BACKINGS = ["pad", "boogie"]
PAD_ROLES = [None, "comp", "sustain"]
TIERS = ["sparse", "groove", "full"]
LANE_KINDS = ["lane2", "stab"]
ENERGIES = ["chill", "groove", "drive"]
DRUM_VOICES = ["kick", "snare", "snare_xstick", "hh_closed", "hh_open", "hh_pedal",
               "ride", "crash", "tom_low", "tom_mid", "tom_hi", "tom_floor",
               "clap", "shaker", "cowbell", "conga_hi", "conga_low", "conga_slap", "clave", "tambourine"]
DRUM_HITS = ".angx"
DRUM_FILLS = [None, "rock_tom", "funk_snare", "jazz_tom"]
NOTE_PC = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}

# Modes, numbered as sc_mode in sc.h, with their scales (must match the chord model).
MODES = {
    "major": (0, [0, 2, 4, 5, 7, 9, 11]),
    "minor": (1, [0, 2, 3, 5, 7, 8, 10]),
    "dorian": (2, [0, 2, 3, 5, 7, 9, 10]),
    "mixolydian": (3, [0, 2, 4, 5, 7, 9, 10]),
    "phrygian": (4, [0, 1, 3, 5, 7, 8, 10]),
    "lydian": (5, [0, 2, 4, 6, 7, 9, 11]),
}

# Slot fields (sc.h): h0 = degree | accidental << 3 | triad_explicit << 5 |
# seventh_auto << 6; h1 = triad | seventh << 3; h2 = tensions; h3 = bass interval.
ACC_NATURAL, ACC_FLAT, ACC_SHARP = 0, 1, 2
TRIAD = {"maj": 0, "min": 1, "dim": 2, "aug": 3, "sus2": 4, "sus4": 5, "power": 6}
SEV = {"none": 0, "b7": 1, "maj7": 2, "six": 3, "dim7": 4}
TEN_9, TEN_11, TEN_13 = 1 << 0, 1 << 3, 1 << 5

# Source quality name -> (triad, seventh, tensions).
QUALITY = {
    "maj": ("maj", "none", 0), "min": ("min", "none", 0), "dim": ("dim", "none", 0),
    "aug": ("aug", "none", 0), "sus2": ("sus2", "none", 0), "sus4": ("sus4", "none", 0),
    "5": ("power", "none", 0), "5oct": ("power", "none", 0),
    "6": ("maj", "six", 0), "min6": ("min", "six", 0), "69": ("maj", "six", TEN_9),
    "add9": ("maj", "none", TEN_9),
    "maj7": ("maj", "maj7", 0), "min7": ("min", "b7", 0), "dom7": ("maj", "b7", 0),
    "min7b5": ("dim", "b7", 0), "dim7": ("dim", "dim7", 0), "min_maj7": ("min", "maj7", 0),
    "maj9": ("maj", "maj7", TEN_9), "min9": ("min", "b7", TEN_9), "dom9": ("maj", "b7", TEN_9),
    "maj11": ("maj", "maj7", TEN_9 | TEN_11), "min11": ("min", "b7", TEN_9 | TEN_11),
    "dom11": ("maj", "b7", TEN_9 | TEN_11),
    "maj13": ("maj", "maj7", TEN_9 | TEN_13), "min13": ("min", "b7", TEN_9 | TEN_13),
    "dom13": ("maj", "b7", TEN_9 | TEN_13),
}

# Labels replaced. Keyed by table id; the value is the label to emit. The comp's, because the brand
# check flags a token in the data's label (a plural written as a number plus letters splits into a
# letter run that collides with a denylisted term). The style's, because a later style is Modern R&B.
LABEL_RENAMES = {
    "funk": "Funk",
    "gallop_32nd_chug": "gallop chug (16th, two 32nd notes, 16th)",
}


def label_of(v: dict, fallback: str) -> str:
    return LABEL_RENAMES.get(fallback, v.get("label", fallback))


ROMAN = {"i": 0, "ii": 1, "iii": 2, "iv": 3, "v": 4, "vi": 5, "vii": 6}


class GenError(Exception):
    pass


def fail(msg: str) -> None:
    raise GenError(msg)


def load(folder: Path, name: str):
    p = folder / name
    if not p.is_file():
        fail(f"missing input table {name}")
    with p.open(encoding="utf-8") as f:
        d = json.load(f)
    return d["data"] if isinstance(d, dict) and "data" in d else d


def c_ident(s: str) -> str:
    """Enum suffix from an id: non-alphanumerics become '_', case is kept."""
    t = re.sub(r"[^A-Za-z0-9]+", "_", s).strip("_")
    if not t:
        fail(f"id {s!r} gives an empty identifier")
    return t


def c_str(s: str) -> str:
    """A C string literal; non-ASCII as UTF-8 hex escapes, split so a following hex
    digit is never read as part of the escape."""
    out = ['"']
    pending_split = False
    for ch in s:
        b = ch.encode("utf-8")
        if len(b) == 1 and 32 <= b[0] < 127:
            if pending_split and ch in "0123456789abcdefABCDEF":
                out.append('" "')
            pending_split = False
            if ch in '"\\':
                out.append("\\" + ch)
            elif ch == "?":
                out.append("\\?")  # no trigraphs
            else:
                out.append(ch)
        else:
            out.extend(f"\\x{x:02X}" for x in b)
            pending_split = True
    out.append('"')
    return "".join(out)


def index_of(table: list, value, what: str) -> int:
    if value not in table:
        fail(f"unknown {what}: {value!r}")
    return table.index(value)


# ---- slot conversion ----------------------------------------------------------------

def slot_bytes(degree: int, acc: int, quality: str | None, seventh_auto: bool) -> list[int]:
    if not 0 <= degree <= 6:
        fail(f"degree {degree} out of range")
    if quality is None:
        h0 = degree | (acc << 3) | ((1 if seventh_auto else 0) << 6)
        return [h0, 0, 0, 0]
    if quality not in QUALITY:
        fail(f"unknown chord quality {quality!r}")
    triad, sev, ten = QUALITY[quality]
    h0 = degree | (acc << 3) | (1 << 5)
    h1 = TRIAD[triad] | (SEV[sev] << 3)
    return [h0, h1, ten, 0]


def parse_roman(rn: str) -> tuple[int, int, str]:
    """Roman numeral text -> (degree 0..6, accidental sign -1/0/+1, quality guess)."""
    sign = 0
    s = rn
    if s.startswith("\u266d"):
        sign, s = -1, s[1:]
    elif s.startswith("\u266f"):
        sign, s = 1, s[1:]
    m = re.match(r"(VII|VI|V|IV|III|II|I|vii|vi|v|iv|iii|ii|i)(.*)$", s)
    if not m:
        fail(f"cannot parse roman numeral {rn!r}")
    letters, rest = m.group(1), m.group(2)
    deg = ROMAN[letters.lower()]
    if "\u00b0" in rest:
        q = "dim"
    elif letters.isupper():
        q = "maj"
    else:
        q = "min"
    return deg, sign, q


def chromatic_slot(tok: dict, mode_scale: list[int]) -> list[int]:
    semis = tok["semis"] % 12
    deg, _sign, q_guess = parse_roman(tok["rn"])
    diff = (semis - mode_scale[deg]) % 12
    if diff == 0:
        acc = ACC_NATURAL
    elif diff == 11:
        acc = ACC_FLAT
    elif diff == 1:
        acc = ACC_SHARP
    else:
        fail(f"token {tok} is not within a semitone of degree {deg + 1}")
    return slot_bytes(deg, acc, tok.get("q", q_guess), False)


def suggested_mode(pid: str, minor_spelled: set[str]) -> str:
    """The mode a progression is meant to be read in. Rule: an explicit mode word in
    the id wins; then the minor-spelled list; then ids that start with a lowercase
    tonic numeral (i-, i_) or the metal_ family read as natural minor; the Andalusian
    cadence is a minor progression. Everything else is major."""
    low = pid.lower()
    for word in ("mixolydian", "dorian", "lydian", "phrygian"):  # "mixolydian" contains "lydian"
        if word in low:
            return word
    if pid in minor_spelled:
        return "minor"
    if re.match(r"^i[-_]", pid) or low.startswith("metal_") or pid == "andalusian":
        return "minor"
    return "major"


def progression_slots(pid: str, items: list, mode: str, overrides: dict) -> list[list[int]]:
    scale = MODES[mode][1]
    sevenths = pid == "diatonic_7ths"
    out = []
    for it in items:
        if isinstance(it, int):
            q = overrides.get(str(it))
            out.append(slot_bytes(it - 1, ACC_NATURAL, q, sevenths and q is None))
        elif isinstance(it, dict) and "semis" in it:
            out.append(chromatic_slot(it, scale))
        elif isinstance(it, dict) and "deg" in it:
            out.append(slot_bytes(int(it["deg"]) - 1, ACC_NATURAL, it.get("q"), False))
        else:
            fail(f"progression {pid}: unknown token {it!r}")
    return out


# ---- encoders -----------------------------------------------------------------------

def comp_step(x) -> int:
    if x == ".":
        return 0
    t = x["t"]
    if t == "deg":
        d = str(x.get("d"))
        t = {"R": "deg_root", "3": "deg_third", "5": "deg_fifth"}.get(d)
        if t is None:
            fail(f"unknown degree target {x!r}")
    tgt = ARP_TARGET if t == "arp" else index_of(COMP_TARGETS, t, "comp target")
    art = index_of(ARTICS, x["a"], "articulation")
    acc = 1 if x.get("acc") else 0
    return tgt | (art << 4) | (acc << 7)


def bass_step(x) -> tuple[int, int]:
    if x == ".":
        return (0, 0)
    iv = int(x["iv"])
    if not -24 <= iv <= 24:
        fail(f"bass interval {iv} out of range")
    flags = 1
    if x.get("acc"):
        flags |= 2
    if x.get("g"):
        flags |= 4
    if x.get("hold"):
        flags |= 8
    if x.get("tie"):
        flags |= 16
    if x.get("pedal"):
        flags |= {"tonic": 32, "fifth": 64}[x["pedal"]]
    return (iv, flags)


def beats_to_ticks(b) -> int:
    t = b * PPQ
    if abs(t - round(t)) > 1e-9:
        fail(f"rhythm duration {b} beats is not a whole tick")
    return int(round(t))


# ---- generation ---------------------------------------------------------------------

class Out:
    def __init__(self) -> None:
        self.c: list[str] = []
        self.h: list[str] = []
        self.tail: list[str] = []  # header lines after the counts
        self.summary: list[tuple[str, int, int]] = []  # name, count, bytes

    def table(self, name: str, count: int, nbytes: int) -> None:
        self.summary.append((name, count, nbytes))


def wrap_numbers(values: list[str], indent: str = "    ", width: int = 88) -> list[str]:
    lines, cur = [], indent
    for v in values:
        piece = v + ", "
        if len(cur) + len(piece) > width and cur.strip():
            lines.append(cur.rstrip())
            cur = indent
        cur += piece
    if cur.strip():
        lines.append(cur.rstrip())
    return lines


def generate(folder: Path, feels_dir: Path | None = None, styles_dir: Path | None = None) -> Out:
    comp = load(folder, "comp_patterns.json")
    bass = load(folder, "bass_figures.json")
    arr = load(folder, "arrangements.json")
    styles = load(folder, "styles.json")
    progs = load(folder, "progressions.json")
    p_over = load(folder, "progression_quality_overrides.json")
    p_rules = load(folder, "progression_root_rules.json")
    cells = load(folder, "rhythm_cells.json")
    lean = load(folder, "feel_lean.json")
    drums = load(folder, "drum_grooves.json")
    drum_vel = load(folder, "drum_velocity.json")
    artic = load(folder, "comp_articulation.json")
    density = load(folder, "density.json")
    swing = load(folder, "swing_ratios.json")
    brange = load(folder, "bass_range.json")
    vorder = load(folder, "voice_order.json")
    scales = load(folder, "scales.json")

    o = Out()
    stage2, o.report = None, None
    o.new = NewStyles(styles_dir, styles_dir.parent / "feels" if styles_dir else None)
    if set(o.new.styles) & set(styles):
        fail("a new style has the id of an old one")
    styles = {**styles, **o.new.styles}
    arr = {**arr, **o.new.recipes}
    if feels_dir is None and (folder / "feels.json").is_file():
        feels_dir = folder
    if feels_dir is not None:
        stage2, o.report = drum_feels.load(feels_dir, comp, bass, drums, arr, list(styles), o.new)
        o.fills = written_fills.build(stage2, stage2.fill_pool, o.report)
        if o.report.errors:
            return o
        comp = {**comp, **stage2.comp}
        bass = {**bass, **stage2.bass}
        arr = {**arr, **stage2.recipes}
    elif o.new.styles:
        fail("new styles need --feels")
    comp_ids, bass_ids = list(comp), list(bass)
    style_ids, prog_ids, scale_ids = list(styles), list(progs), list(scales)
    minor_spelled = set(p_rules.get("minor_spelled_progressions", []))

    seen: set[str] = set()

    def enum_name(prefix: str, pid: str) -> str:
        n = f"{prefix}{c_ident(pid)}"
        if n in seen:
            fail(f"identifier collision: {n}")
        seen.add(n)
        return n

    C, H = o.c, o.h

    # -- comp patterns
    pool: list[int] = []
    rows = []
    H.append("/* Comp patterns (cells on a 4/4 grid). */")
    H.append("typedef enum {")
    for k in comp_ids:
        v = comp[k]
        steps = int(v["div"]) * 4 * int(v["bars"])
        grids = [v["grid"]] + list(v.get("vary", []))
        for g in grids:
            if len(g) != steps:
                fail(f"comp {k}: grid of {len(g)} steps, expected {steps}")
        if steps > 255 or len(grids) > 255:
            fail(f"comp {k}: too large")
        cat = index_of(CATEGORIES, v["category"], "category")
        flags = 0
        if v.get("noSwing"):
            flags |= 1
        if cat != 0:
            flags |= 2  # needs retargeting before it plays on keys or synth
        if cat == 2:
            flags |= 4
        if v.get("retarget"):
            flags |= 2
        if v.get("line"):
            flags |= 8
        flags |= 16 * bool(v.get("parallel")) | 32 * bool(v.get("constant"))
        rows.append((k, label_of(v, k), len(pool), int(v["div"]), int(v["bars"]), steps,
                     len(grids) - 1, cat, flags, int(v.get("octave", 0))))
        for g in grids:
            pool.extend(comp_step(x) for x in g)
        H.append(f"    {enum_name('SC_BAND_COMP_', k)},")
    H.append("    SC_BAND_COMP_COUNT")
    H.append("} sc_band_comp_id;")
    H.append("")
    C.append(f"const uint8_t sc_band_comp_steps[{len(pool)}] = {{")
    C.extend(wrap_numbers([f"0x{b:02X}" for b in pool]))
    C.append("};")
    C.append("")
    C.append("const sc_band_comp_pattern sc_band_comp_patterns[SC_BAND_COMP_COUNT] = {")
    for (k, label, off, div, bars, steps, nvar, cat, flags, octave) in rows:
        C.append(f"    {{ {c_str(k)}, {c_str(label)}, {off}, {div}, {bars}, {steps}, {nvar}, "
                 f"{cat}, 0x{flags:02X}, {octave} }},")
    C.append("};")
    C.append("")
    o.table("comp patterns", len(rows), 0)
    o.table("comp steps (pool, all grids)", len(pool), len(pool))
    comp_pool_len = len(pool)

    # -- bass figures
    bpool: list[tuple[int, int]] = []
    brows = []
    H.append("/* Bass figures. */")
    H.append("typedef enum {")
    for k in bass_ids:
        v = bass[k]
        if v["kind"] == "gen":
            gen = BASS_GENERATORS.get(k)
            if gen is None:
                fail(f"bass {k}: unknown generator")
            brows.append((k, label_of(v, k), len(bpool), 0, 0, 0, gen))
        else:
            steps = int(v["div"]) * 4 * int(v["bars"])
            if len(v["grid"]) != steps:
                fail(f"bass {k}: grid of {len(v['grid'])} steps, expected {steps}")
            brows.append((k, label_of(v, k), len(bpool), int(v["div"]), int(v["bars"]),
                          steps, 0))
            bpool.extend(bass_step(x) for x in v["grid"])
        H.append(f"    {enum_name('SC_BAND_BASS_', k)},")
    H.append("    SC_BAND_BASS_COUNT")
    H.append("} sc_band_bass_id;")
    H.append("")
    C.append(f"const sc_band_bass_step sc_band_bass_steps[{len(bpool)}] = {{")
    C.extend(wrap_numbers([f"{{ {iv}, {fl} }}" for iv, fl in bpool]))
    C.append("};")
    C.append("")
    C.append("const sc_band_bass_figure sc_band_bass_figures[SC_BAND_BASS_COUNT] = {")
    for (k, label, off, div, bars, steps, gen) in brows:
        C.append(f"    {{ {c_str(k)}, {c_str(label)}, {off}, {div}, {bars}, {steps}, {gen} }},")
    C.append("};")
    C.append("")
    o.table("bass figures", len(brows), 0)
    o.table("bass steps (pool)", len(bpool), 2 * len(bpool))

    # -- scales (for style lead scales)
    H.append("/* Scales offered to a lead seat (intervals above the tonic). */")
    H.append("typedef enum {")
    C.append("const sc_band_scale sc_band_scales[SC_BAND_SCALE_COUNT] = {")
    for k in scale_ids:
        iv = scales[k]
        if len(iv) > 8 or any(not 0 <= x < 12 for x in iv):
            fail(f"scale {k}: bad intervals")
        H.append(f"    {enum_name('SC_BAND_SCALE_', k)},")
        body = ", ".join(str(x) for x in iv)
        C.append(f"    {{ {c_str(k)}, {len(iv)}, {{ {body} }} }},")
    H.append("    SC_BAND_SCALE_COUNT")
    H.append("} sc_band_scale_id;")
    H.append("")
    C.append("};")
    C.append("")
    o.table("scales", len(scale_ids), 0)

    # -- progressions
    H.append("/* Common progressions as chord slots relative to the key. */")
    H.append("typedef enum {")
    slots: list[list[int]] = []
    prow = []
    for k in prog_ids:
        mode = suggested_mode(k, minor_spelled)
        s = progression_slots(k, progs[k], mode, p_over.get(k, {}))
        if not 1 <= len(s) <= 16:
            fail(f"progression {k}: {len(s)} chords")
        prow.append((k, MODES[mode][0], len(slots), len(s)))
        slots.extend(s)
        H.append(f"    {enum_name('SC_BAND_PROG_', k)},")
    H.append("    SC_BAND_PROG_COUNT")
    H.append("} sc_band_prog_id;")
    H.append("")
    C.append(f"const uint8_t sc_band_prog_slots[{len(slots)}][4] = {{")
    C.extend(wrap_numbers(["{ " + ", ".join(f"0x{b:02X}" for b in s) + " }" for s in slots]))
    C.append("};")
    C.append("")
    C.append("const sc_band_progression sc_band_progressions[SC_BAND_PROG_COUNT] = {")
    for (k, mode, off, n) in prow:
        C.append(f"    {{ {c_str(k)}, {off}, {n}, {mode} }},")
    C.append("};")
    C.append("")
    o.table("progressions", len(prow), 0)
    o.table("progression slots (pool)", len(slots), 4 * len(slots))

    # -- styles
    H.append("/* Style presets: harmony defaults and swing feel (sound fields are not part")
    H.append(" * of the data). */")
    H.append("typedef enum {")
    sprog: list[int] = []
    sscale: list[int] = []
    srows = []
    for k in style_ids:
        v = styles[k]
        key = v["defaultKey"]
        if key not in NOTE_PC:
            fail(f"style {k}: key {key!r}")
        pr = [index_of(prog_ids, p, "progression") for p in v["progressions"]]
        sc = [index_of(scale_ids, p, "scale") for p in v["leadScales"]]
        feel = v.get("feel", {})
        srows.append((k, label_of(v, k), NOTE_PC[key],
                      index_of(DEPTHS, v["chordDepth"], "chord depth"),
                      index_of(OVERRIDES, v["chordOverride"], "chord override"),
                      1 if v.get("guideTones") else 0,
                      index_of(SWINGS, feel.get("swing", "straight"), "swing"),
                      index_of(BACKINGS, feel.get("backingStyle", "pad"), "backing"),
                      index_of(PAD_ROLES, v.get("padRole"), "pad role"),
                      len(sprog), len(pr), len(sscale), len(sc)))
        sprog.extend(pr)
        sscale.extend(sc)
        H.append(f"    {enum_name('SC_BAND_STYLE_', k)},")
    H.append("    SC_BAND_STYLE_COUNT")
    H.append("} sc_band_style_id;")
    H.append("")
    C.append(f"const uint8_t sc_band_style_progs[{len(sprog)}] = {{")
    C.extend(wrap_numbers([str(x) for x in sprog]))
    C.append("};")
    C.append(f"const uint8_t sc_band_style_scales[{len(sscale)}] = {{")
    C.extend(wrap_numbers([str(x) for x in sscale]))
    C.append("};")
    C.append("")
    C.append("const sc_band_style sc_band_styles[SC_BAND_STYLE_COUNT] = {")
    for r in srows:
        C.append(f"    {{ {c_str(r[0])}, {c_str(r[1])}, " + ", ".join(str(x) for x in r[2:]) + " },")
    C.append("};")
    C.append("")
    o.table("styles", len(srows), 0)

    # -- drum grooves
    dpool: list[int] = []
    drolls: dict[int, int] = {}                        # step in the pool -> roll byte
    dlanes: list[tuple[int, int, int, int, int]] = []  # offset, voice, div, steps, vel
    dover: list[tuple[int, int]] = []                  # lane offset, lane count
    drows = []
    drum_ids = list(drums)

    def add_lanes(gid: str, lanes: list, bars: int) -> tuple[int, int]:
        first = len(dlanes)
        for ln in lanes:
            div = int(ln["div"])
            steps = div * 4 * bars
            pat = ln["pat"]
            if len(pat) != steps or steps > 255:
                fail(f"drum groove {gid}: lane {ln['lane']} has {len(pat)} steps, expected {steps}")
            vel = round(float(ln.get("vel", 1.0)) * 100)
            if not 1 <= vel <= 100:
                fail(f"drum groove {gid}: lane velocity {vel}")
            dlanes.append((len(dpool), index_of(DRUM_VOICES, ln["lane"], "drum voice"), div,
                           steps, vel))
            for ch in pat:
                if ch not in DRUM_HITS:
                    fail(f"drum groove {gid}: unknown hit {ch!r}")
                dpool.append(DRUM_HITS.index(ch))
        return first, len(dlanes) - first

    dtiers: list[int] = []  # second stage: tier mask per lane

    def add_split(g) -> tuple[int, int]:
        first = len(dlanes)
        for L in g.lanes:
            if L.steps > 255 or not 1 <= L.vel <= 100:
                fail(f"drum groove {g.id}: lane of {L.steps} steps at {L.vel}")
            dlanes.append((len(dpool), index_of(DRUM_VOICES, L.voice, "drum voice"), L.div,
                           L.steps, L.vel))
            dtiers.extend([0] * (len(dlanes) - 1 - len(dtiers)) + [L.tiers])
            drolls.update({len(dpool) + i: r for i, r in enumerate(L.roll) if r})
            dpool.extend(L.bytes())
        return first, len(dlanes) - first

    H.append("/* Drum grooves (the drummer's patterns; the drums seat reads them). */")
    H.append("typedef enum {")
    if stage2:
        drum_ids = list(stage2.grooves)
    for k in drum_ids:
        v = drums.get(k)
        if stage2:
            g = stage2.grooves[k]
            lo, ln = add_split(g)
            if v is None:
                v = {"div": g.div, "bars": g.bars, "preSwung": g.pre_swung, "fillFamily": g.family,
                     "fillEveryBars": g.general_every if g.family else 0}
        bars = int(v.get("bars", 1))
        if not stage2:
            lo, ln = add_lanes(k, v["lanes"], bars)
        oo, on = len(dover), 0
        for ov in v.get("overlays", []):
            dover.append(add_lanes(k, ov, 1))
            on += 1
        dtiers.extend([7] * (len(dlanes) - len(dtiers)))
        flags = 1 if v.get("preSwung") else 0
        drows.append((k, lo, ln, int(v["div"]), bars,
                      index_of(DRUM_FILLS, v.get("fillFamily"), "fill family"),
                      int(v.get("fillEveryBars", 0)), flags, oo, on))
        H.append(f"    {enum_name('SC_BAND_DRUM_', k)},")
    H.append("    SC_BAND_DRUM_COUNT")
    H.append("} sc_band_drum_id;")
    H.append("")
    C.append(f"const uint8_t sc_band_drum_steps[{len(dpool)}] = {{")
    C.extend(wrap_numbers([str(b) for b in dpool]))
    C.append("};")
    C.append(f"const sc_band_drum_lane sc_band_drum_lanes[{len(dlanes)}] = {{")
    C.extend(wrap_numbers(["{ " + ", ".join(str(x) for x in r) + " }" for r in dlanes]))
    C.append("};")
    C.append(f"const sc_band_drum_overlay sc_band_drum_overlays[{max(len(dover), 1)}] = {{")
    C.extend(wrap_numbers([f"{{ {a}, {b} }}" for a, b in dover] or ["{ 0, 0 }"]))
    C.append("};")
    C.append("const sc_band_drum_groove sc_band_drum_grooves[SC_BAND_DRUM_COUNT] = {")
    for r in drows:
        C.append(f"    {{ {c_str(r[0])}, " + ", ".join(str(x) for x in r[1:]) + " },")
    C.append("};")
    if set(drum_vel) != set("angx"):
        fail("drum velocity table changed")
    C.append("const uint8_t sc_band_drum_hit_pct[5] = { 0, "
             + ", ".join(str(round(drum_vel[ch] * 100)) for ch in "angx") + " };")
    C.append("")
    o.table("drum grooves", len(drows), 0)
    o.table("drum lanes", len(dlanes), 0)
    o.table("drum overlays", len(dover), 0)
    o.table("drum steps (pool)", len(dpool), len(dpool))

    # -- arrangement recipes
    feels: list[str] = []
    for key in arr:
        parts = key.split(":")
        if len(parts) != 3:
            fail(f"arrangement key {key!r}")
        if parts[1] not in feels:
            feels.append(parts[1])
    if feels[0] != "default":
        feels.remove("default")
        feels.insert(0, "default")
    H.append("/* Arrangement feel variants (index 0 is the style's default). */")
    H.append("typedef enum {")
    for f in feels:
        H.append(f"    {enum_name('SC_BAND_FEEL_', f)},")
    H.append("    SC_BAND_FEEL_COUNT")
    H.append("} sc_band_feel_id;")
    H.append("")
    C.append("const char *const sc_band_feel_names[SC_BAND_FEEL_COUNT] = {")
    C.append("    " + ", ".join(c_str(f) for f in feels))
    C.append("};")
    C.append("")
    C.append("const sc_band_recipe sc_band_recipes[SC_BAND_RECIPE_COUNT] = {")
    nrec = 0
    for key, v in arr.items():
        st, fe, ti = key.split(":")
        picks = v["picks"]
        ens = v.get("ensemble", {})
        ef = 0
        for bit, name in ((1, "bass"), (2, "comp"), (4, "pad"), (8, "drums")):
            if ens.get(name, "off") == "on":
                ef |= bit
        lanes = v.get("extraCompLanes", [])
        if len(lanes) > 1:
            fail(f"recipe {key}: more than one extra lane")
        lane_comp, lane_kind = 255, 255
        if lanes:
            lane_comp = index_of(comp_ids, lanes[0]["cell"], "lane comp pattern")
            lane_kind = index_of(LANE_KINDS, lanes[0]["id"], "lane kind")
        drum = 255
        if "drums" in picks:
            drum = index_of(drum_ids, picks["drums"], "drum groove")
        elif ef & 8:
            fail(f"recipe {key}: drums on but no groove picked")
        C.append(f"    {{ {index_of(style_ids, st, 'style')}, {feels.index(fe)}, "
                 f"{index_of(TIERS, ti, 'tier')}, {index_of(comp_ids, picks['comp'], 'comp')}, "
                 f"{index_of(bass_ids, picks['bass'], 'bass')}, {ef}, {lane_comp}, {lane_kind}, "
                 f"{drum} }},")
        nrec += 1
    C.append("};")
    C.append("")
    o.table("arrangement recipes", nrec, 0)
    o.table("arrangement feel variants", len(feels), 0)

    # -- rhythm cells
    cpool: list[int] = []
    crows = []
    for k, v in cells.items():
        t = [beats_to_ticks(b) for b in v["beats"]]
        if sum(t) % PPQ:
            fail(f"rhythm cell {k}: does not sum to whole beats")
        crows.append((k, label_of(v, k), len(cpool), len(t)))
        cpool.extend(t)
    H.append("/* Rhythm cells. */")
    H.append("typedef enum {")
    for k, *_ in crows:
        H.append(f"    {enum_name('SC_BAND_CELL_', k)},")
    H.append("    SC_BAND_CELL_COUNT")
    H.append("} sc_band_cell_id;")
    H.append("")
    C.append(f"const uint16_t sc_band_cell_ticks[{len(cpool)}] = {{")
    C.extend(wrap_numbers([str(x) for x in cpool]))
    C.append("};")
    C.append("const sc_band_cell sc_band_cells[SC_BAND_CELL_COUNT] = {")
    for (k, label, off, n) in crows:
        C.append(f"    {{ {c_str(k)}, {c_str(label)}, {off}, {n} }},")
    C.append("};")
    C.append("")
    o.table("rhythm cells", len(crows), 0)
    o.table("rhythm cell onsets (pool)", len(cpool), 2 * len(cpool))

    # -- feel lean rows
    C.append("const sc_band_lean sc_band_leans[SC_BAND_LEAN_COUNT] = {")
    nlean = 0
    for k, v in lean.items():
        extra = set(v) - {"comp_sec", "bass_sec", "snare_sec", "xstick_sec"}
        if extra:
            fail(f"lean {k}: unknown fields {sorted(extra)}")
        cu = round(v.get("comp_sec", 0) * 1e6)
        bu = round(v.get("bass_sec", 0) * 1e6)
        su = round(v.get("snare_sec", 0) * 1e6)
        xu = round(v.get("xstick_sec", 0) * 1e6)
        C.append(f"    {{ {index_of(style_ids, k, 'style')}, {cu}, {bu}, {su}, {xu} }},")
        nlean += 1
    C.append("};")
    C.append("")
    o.table("feel lean rows", nlean, 0)

    # -- small tables
    lf = artic["length_fraction_of_step"]
    lens = []
    for a in ARTICS:
        if a == "sus":
            lens.append("SC_BAND_LEN_TO_NEXT")
        elif a == "ring":
            lens.append("SC_BAND_LEN_TO_END")
        else:
            lens.append(str(OWN_ARTIC_PCT[a] if a in OWN_ARTIC_PCT else round(lf[a] * 100)))
    vt = artic["velocity_tiers"]
    C.append("const uint8_t sc_band_artic_len_pct[SC_BAND_ARTIC_COUNT] = { " + ", ".join(lens) + " };")
    C.append("const uint8_t sc_band_vel_tier_pct[3] = { "
             + ", ".join(str(round(vt[t] * 100)) for t in ("ghost", "normal", "accent")) + " };")
    C.append("const uint16_t sc_band_swing_permille[3] = { "
             + ", ".join(str(round(swing[s] * 1000)) for s in SWINGS) + " };")
    if density["tiers"] != TIERS:
        fail("density tiers changed")
    ep = density["energy_pin"]
    C.append("const uint8_t sc_band_energy_tier[3] = { "
             + ", ".join(str(int(ep[e]) - 1) for e in ENERGIES) + " };")
    ev = density["energy_velocity_scale"]
    C.append("const uint8_t sc_band_tier_vel_pct[3] = { "
             + ", ".join(str(round(ev[str(i)] * 100)) for i in (1, 2, 3)) + " };")
    C.append(f"const sc_band_bass_limits sc_band_bass_range = {{ {brange['BASS_FIG_FLOOR']}, "
             f"{brange['BASS_FIG_CEIL']}, {brange['BASS_ROOT_CAP']} }};")
    C.append("const sc_band_voice_rank sc_band_voice_order[SC_BAND_VOICE_ORDER_COUNT] = {")
    for k, r in vorder.items():
        C.append(f"    {{ {c_str(k)}, {int(r)} }},")
    C.append("};")
    C.append("")
    o.table("articulations", len(ARTICS), len(ARTICS))
    o.table("velocity tiers", 3, 3)
    o.table("swing ratios", 3, 6)
    o.table("density tiers / energy", 3, 6)
    o.table("bass range", 1, 3)
    o.table("voice order", len(vorder), 0)

    o.counts = {
        "SC_BAND_RECIPE_COUNT": nrec, "SC_BAND_LEAN_COUNT": nlean,
        "SC_BAND_VOICE_ORDER_COUNT": len(vorder),
        "SC_BAND_COMP_POOL": comp_pool_len, "SC_BAND_BASS_POOL": len(bpool),
        "SC_BAND_PROG_POOL": len(slots), "SC_BAND_CELL_POOL": len(cpool),
        "SC_BAND_STYLE_PROG_POOL": len(sprog), "SC_BAND_STYLE_SCALE_POOL": len(sscale),
        "SC_BAND_DRUM_POOL": len(dpool), "SC_BAND_DRUM_LANE_COUNT": len(dlanes),
        "SC_BAND_DRUM_OVERLAY_COUNT": max(len(dover), 1),
    }
    if stage2:
        emit_stage2(o, stage2, style_ids, drum_ids, feels, dtiers, comp_ids, bass, bass_ids)
        lines, counts, size = written_fills.tables(o.fills, drum_ids, DRUM_VOICES, wrap_numbers)
        C.extend(lines)
        o.counts.update(counts)
        o.table("written fills", len(o.fills.defs), size)
    C.append("const uint8_t sc_band_drum_rolls[SC_BAND_DRUM_POOL] = {")
    C.extend(wrap_numbers([f"[{k}] = {v}" for k, v in sorted(drolls.items())] or ["0"]))
    C.append("};")
    o.table("drum rolls", len(drolls), 0)
    return o


def feel_parts(f: dict, comp_ids: list) -> str:
    second, drag = f.get("second", {}), f.get("drag", {})
    comp = [comp_ids.index(x) if x else 255 for x in second.get("comp", [None] * 3)]
    row = [comp, second.get("level", 0), drag.get("chords", [0, 0]), drag.get("bass", [0, 0]),
           [None, "tonic", "fifth"].index(f.get("drone")), int(f.get("drummer") == "out")]
    return "{ " + ", ".join(f"{{ {', '.join(map(str, x))} }}" if isinstance(x, list) else str(x) for x in row) + " }"


def emit_stage2(o: Out, s, style_ids: list, drum_ids: list, feels: list, dtiers: list,
                comp_ids: list, bass: dict, bass_ids: list) -> None:
    """The tables that only the second stage of the drummer has."""
    C, T = o.c, o.tail
    T.append("/* ---- Density tiers and feels ---- */")
    T.append("")
    T.append("/* Banks of fills, and sets of moves a groove takes its variations from. */")
    T.append("typedef enum {")
    T.extend(f"    SC_BAND_BANK_{c_ident(b)}," for b in s.banks)
    T.append("    SC_BAND_BANK_COUNT")
    T.append("} sc_band_fill_bank;")
    T.append("typedef enum {")
    T.extend(f"    SC_BAND_MOVES_{c_ident(m)}," for m in s.move_sets)
    T.append("    SC_BAND_MOVES_COUNT")
    T.append("} sc_band_move_set;")
    T.append(STAGE2_TYPES)
    C.append("const uint8_t sc_band_drum_lane_tiers[SC_BAND_DRUM_LANE_COUNT] = {")
    C.extend(wrap_numbers([str(x) for x in dtiers]))
    C.append("};")
    C.append("const sc_band_drum_info sc_band_drum_infos[SC_BAND_DRUM_COUNT] = {")
    for k in drum_ids:
        g = s.grooves[k]
        fl = [n for n, on in (("TIERED", g.marked), ("FLOW", g.flow),
                              ("CLAVE", g.timeline in ("hand", "clave")), ("BELL", g.timeline == "time"),
                              ("COMPOUND", g.compound), ("BRUSH", g.brush),
                              ("TWO_KICKS", g.double), ("PLAIN", g.plain)) if on]
        bank = f"SC_BAND_BANK_{c_ident(g.bank)}" if g.bank else "SC_BAND_NONE"
        mset = f"SC_BAND_MOVES_{c_ident(g.moves)}" if g.moves else "SC_BAND_NONE"
        C.append(f"    {{ {{ {', '.join(map(str, g.fill_every))} }}, "
                 f"{{ {', '.join(map(str, g.turn_beats))} }}, {bank}, {mset}, "
                 f"{' | '.join('SC_BAND_INFO_' + x for x in fl) or '0'}, {g.overlays_from} }},")
    C.append("};")
    lens = [x for k in bass_ids if bass[k]["kind"] != "gen"
            for x in bass[k].get("lens", [0] * len(bass[k]["grid"]))]
    C.append("const uint8_t sc_band_bass_lens[SC_BAND_BASS_POOL] = {")
    C.extend(wrap_numbers([str(x) for x in lens]))
    C.append("};")
    o.table("bass lengths", len(lens), len(lens))
    slides = [x for k in bass_ids if bass[k]["kind"] != "gen"
              for x in bass[k].get("slides", [(0, 0)] * len(bass[k]["grid"]))]
    C.append("const sc_band_bass_slide sc_band_bass_slides[SC_BAND_BASS_POOL] = {")
    C.extend(wrap_numbers([f"{{ {a}, {b} }}" for a, b in slides]))
    C.append("};")
    o.table("bass slides", len(slides), 2 * len(slides))
    touch = lambda f, x: (f"{{ {', '.join(map(str, f.get('loose' + x, f.get('loose', [255] * 4))))} }}, "
                          f"{f.get('strum' + x, f.get('strum', 255))}")
    some = lambda ids, names: ", ".join(str(ids.index(x)) for x in names) if names else "255, 255, 255"
    rows, nexts, parts = [], [], []
    for st in style_ids:
        for f in s.feels.get(st, []):
            at = 255
            if f["drumsNext"] or any(k.endswith("Next") for k in f if k != "drumsNext"):
                at = len(nexts)
                drums = drum_ids.index(f["drumsNext"]) if f["drumsNext"] else 255
                nexts.append(
                    f"    {{ {c_str(f.get('nameNext', f['name']))}, "
                    f"{{ {', '.join(map(str, f.get('bpmNext', f['bpm'])))} }}, "
                    f"{f.get('swingNext', f['swing'])}, {f['grid']}, "
                    f"{{ {', '.join(map(str, f.get('leanNext', f['lean'])))} }}, {drums}, "
                    f"{{ {some(comp_ids, f.get('compNext'))} }}, {{ {some(bass_ids, f.get('bassNext'))} }}, "
                    f"{int(bool(f.get('easeNext')))}, {touch(f, 'Next')} }},")
            rows.append(f"    {{ {c_str(f['name'])}, {style_ids.index(st)}, {feels.index(f['id'])}, "
                        f"{{ {', '.join(map(str, f['bpm']))} }}, {f['swing']}, {f['grid']}, "
                        f"{{ {', '.join(map(str, f['lean']))} }}, "
                        f"{round(f.get('kitLevel', 1) * 100)}, {touch(f, '')}, {at}, {f.get('arp', 0)} }},")
            parts.append(feel_parts(f, comp_ids))
    n = len(rows)
    C.append("const sc_band_style_feel sc_band_style_feels[SC_BAND_STYLE_FEEL_COUNT] = {")
    C.extend(rows)
    C.append("};")
    C.append("const sc_band_feel_next sc_band_feel_nexts[SC_BAND_FEEL_NEXT_COUNT] = {")
    C.extend(nexts)
    C.append("};")
    C.append("const uint8_t sc_band_style_plain[SC_BAND_STYLE_COUNT] = {")
    plain = [s.plain.get(st) for st in style_ids]
    C.extend(wrap_numbers([str(drum_ids.index(g)) if g else "SC_BAND_NONE" for g in plain]))
    C.append("};")
    C.append("const uint8_t sc_band_style_default[SC_BAND_STYLE_COUNT][2] = {")
    C.extend(wrap_numbers([f"{{ {', '.join(map(str, s.first.get(st, [0, 0])))} }}" for st in style_ids]))
    C.append("};")
    C.append("const sc_band_feel_parts sc_band_style_feel_parts[SC_BAND_STYLE_FEEL_COUNT] = {")
    C.extend(wrap_numbers(parts))
    C.append("};")
    C.append("")
    o.counts["SC_BAND_FEEL_NEXT_COUNT"] = len(nexts)
    o.table("feels with newer parts", len(nexts), 0)
    o.counts["SC_BAND_STYLE_FEEL_COUNT"] = n
    o.table("style feels", n, 0)


STAGE2_TYPES = """
/* A drum step byte also says when it plays: bits 0-2 sc_band_drum_hit, bits 3-4 the first tier
 * it is in (sc_band_tier), bits 5-7 how a kick is tied to the bass (sc_band_kick_lock). */
typedef enum {
    SC_BAND_LOCK_NONE = 0,
    SC_BAND_LOCK_ANCHOR,   /* the bass plays here too; never moved */
    SC_BAND_LOCK_FIXED,    /* never moved */
    SC_BAND_LOCK_LOOSE,    /* a take may drop it or shift it */
    SC_BAND_LOCK_OPTIONAL  /* a rest that may become a kick */
} sc_band_kick_lock;
static inline uint8_t sc_band_drum_step_hit(uint8_t s)  { return (uint8_t)(s & 7u); }
static inline uint8_t sc_band_drum_step_from(uint8_t s) { return (uint8_t)((s >> 3) & 3u); }
static inline uint8_t sc_band_drum_step_lock(uint8_t s) { return (uint8_t)(s >> 5); }

enum {
    SC_BAND_INFO_TIERED    = 1 << 0, /* density changes the notes, not only the loudness */
    SC_BAND_INFO_FLOW      = 1 << 1, /* a continuous figure */
    SC_BAND_INFO_CLAVE     = 1 << 2, /* the snare hand, or the clave, carries a timeline: never edited or leaned */
    SC_BAND_INFO_BELL      = 1 << 3, /* the same for the hat or ride hand */
    SC_BAND_INFO_COMPOUND  = 1 << 4, /* 12/8: all three triplets count */
    SC_BAND_INFO_BRUSH     = 1 << 5, /* wants brushes: the sticks play it softer */
    SC_BAND_INFO_TWO_KICKS = 1 << 6, /* two kick pedals */
    SC_BAND_INFO_PLAIN     = 1 << 7  /* the plain drummer's: the same bar all the way, no fills */
};
/* More comp targets, notes of the seat's voicing: its lowest, the one at count / 2, the second from
 * below, and the top with the nearest note a minor third or more under it. */
enum {
    SC_BAND_T_LOW = SC_BAND_T_COUNT, SC_BAND_T_MID, SC_BAND_T_LOW2, SC_BAND_T_PAIR,
    SC_BAND_T_LAST = SC_BAND_T_PAIR
};
/* And the last there can be, for the fast chip arpeggio: the whole voicing on one voice (sc_arp.h). */
enum { SC_BAND_T_ARP = 15 };

/* What a groove has beside its lanes. The arrays are per tier. */
typedef struct sc_band_drum_info {
    uint8_t fill_every[3]; /* bars from fill to fill, 0 = none; read where the groove has written fills */
    uint8_t turn_beats[3]; /* length of a phrase's end, 0 = a pickup; the same */
    uint8_t bank;          /* sc_band_fill_bank or SC_BAND_NONE; not read yet */
    uint8_t moves;         /* sc_band_move_set or SC_BAND_NONE; not read yet */
    uint8_t flags;         /* SC_BAND_INFO_* */
    uint8_t overlays_from; /* first tier with overlays */
} sc_band_drum_info;

/* One feel of a style, in the order the style numbers them; feel 0 is the default. */
typedef struct sc_band_style_feel {
    const char *name;     /* at most 12 characters */
    uint8_t style, feel;  /* sc_band_style_id, sc_band_feel_id */
    uint8_t bpm[3];       /* lowest, start, highest */
    uint8_t swing_pct;    /* 50..67 */
    uint8_t swing_grid;   /* 8 or 16 */
    int8_t  lean_ms[5];   /* comp, bass, backbeat, ghost notes, hats and ride; + late */
    uint8_t kit_pct;      /* scale on the drums seat's level */
    uint8_t loose_ms[4];  /* chords, bass, section, drums; SC_BAND_NONE: as every style has it */
    uint8_t strum_ms;     /* the same for the chords' strum */
    uint8_t next;         /* into sc_band_feel_nexts, SC_BAND_NONE if it has nothing newer */
    uint8_t arp_hz;       /* how fast its SC_BAND_T_ARP chords go round (sc_feel.arp_rate), 0 = as the chip */
} sc_band_style_feel;

/* What a feel becomes with sc_song.drums_next: the same fields, and the parts that differ. */
typedef struct sc_band_feel_next {
    const char *name;
    uint8_t bpm[3];
    uint8_t swing_pct, swing_grid;
    int8_t  lean_ms[5];
    uint8_t drums, comp[3], bass[3]; /* per tier; SC_BAND_NONE: as it plays now */
    uint8_t ease;                    /* its triplets even out above 140 BPM */
    uint8_t loose_ms[4], strum_ms;
} sc_band_feel_next;

extern const uint8_t sc_band_drum_lane_tiers[SC_BAND_DRUM_LANE_COUNT]; /* bit per sc_band_tier */

/* A roll: one written hit split into even ones. Bits 0-2 the kind, bits 3-4 the ramp; 0 = a single
 * hit. Beside sc_band_drum_steps, and above the hit in the edits of a take. */
typedef enum {
    SC_BAND_ROLL_NONE = 0, SC_BAND_ROLL_2, SC_BAND_ROLL_3, SC_BAND_ROLL_4, SC_BAND_ROLL_6,
    SC_BAND_ROLL_3_OVER_2, SC_BAND_ROLL_6_OVER_2, /* over two steps */
    SC_BAND_ROLL_FLAM, /* a soft stroke just before the hit, by the clock and not on the grid; no ramp */
    SC_BAND_ROLL_COUNT
} sc_band_roll;
enum { SC_BAND_RAMP_FLAT = 0, SC_BAND_RAMP_UP, SC_BAND_RAMP_DOWN };
extern const uint8_t sc_band_drum_rolls[SC_BAND_DRUM_POOL];
static inline int sc_band_roll_hits(uint8_t r)
{
    static const uint8_t hits[8] = { 1, 2, 3, 4, 6, 3, 6, 2 };
    return hits[r & 7u];
}
static inline int sc_band_roll_steps(uint8_t r) { return (r & 7u) == 5u || (r & 7u) == 6u ? 2 : 1; }
static inline int sc_band_roll_ramp(uint8_t r)  { return r >> 3 & 3; }
extern const sc_band_drum_info sc_band_drum_infos[SC_BAND_DRUM_COUNT];

/* A fill written for the grooves of a style: `beats` long, up to where it lands. What is not in its
 * lanes is silent, but for the voices in `keeps` and the hand percussion, which play on. */
enum { SC_BAND_FILL_AUTO = 1, SC_BAND_FILL_TURN = 2, SC_BAND_FILL_PRESS = 4 };
enum { SC_BAND_GROOVE_FILLS_MAX = 6, SC_BAND_FILL_HITS_MAX = 40 }; /* rolls counted as their hits */
typedef struct sc_band_fill_def {
    uint16_t lane_offset; /* into sc_band_fill_lanes */
    uint16_t keeps;       /* a bit per sc_band_drum_voice */
    uint8_t  lane_count;  /* 0: silence */
    uint8_t  beats;       /* 1, 2 or 4 */
    uint8_t  use;         /* SC_BAND_FILL_* */
    uint8_t  low;         /* few notes, or a hole */
    uint8_t  crash;       /* played by himself it lands on one */
} sc_band_fill_def;
extern const sc_band_fill_def sc_band_fill_defs[SC_BAND_FILL_DEF_COUNT + 1];
/* Lanes as those of a groove, `steps` over the fill. A step: bits 0-2 the hit, above them its roll. */
extern const sc_band_drum_lane sc_band_fill_lanes[SC_BAND_FILL_LANE_COUNT + 1];
extern const uint8_t sc_band_fill_steps[SC_BAND_FILL_POOL + 1];
/* The fills of a groove, the preferred one first: `count` numbers from `offset` in sc_band_fill_ids. */
typedef struct sc_band_groove_fill_list { uint16_t offset; uint8_t count; } sc_band_groove_fill_list;
extern const sc_band_groove_fill_list sc_band_groove_fills[SC_BAND_DRUM_COUNT];
extern const uint8_t sc_band_fill_ids[SC_BAND_FILL_ID_COUNT + 1];

/* Length of a bass step's note in tenths of a step; 0 = nine tenths, or to the next note if held.
 * Beside sc_band_bass_steps. */
extern const uint8_t sc_band_bass_lens[SC_BAND_BASS_POOL];
/* How a bass step's note begins: `len` quarters of a 16th from `from` semitones off its pitch, or from the
 * pitch of the note before. len 0: on its pitch. Beside sc_band_bass_steps. */
#define SC_BAND_SLIDE_PREV 127
typedef struct sc_band_bass_slide { int8_t from; uint8_t len; } sc_band_bass_slide;
extern const sc_band_bass_slide sc_band_bass_slides[SC_BAND_BASS_POOL];
extern const sc_band_style_feel sc_band_style_feels[SC_BAND_STYLE_FEEL_COUNT];
extern const sc_band_feel_next sc_band_feel_nexts[SC_BAND_FEEL_NEXT_COUNT];
/* The groove of a style's plain drummer (sc_band_drum_id), SC_BAND_NONE if it has none. */
extern const uint8_t sc_band_style_plain[SC_BAND_STYLE_COUNT];
/* The feel a style starts with, by its own number: now, and with sc_song.drums_next. */
extern const uint8_t sc_band_style_default[SC_BAND_STYLE_COUNT][2];

/* What else a feel brings, beside sc_band_style_feels. */
typedef struct sc_band_feel_parts {
    uint8_t second[3];      /* chords pattern of the second part per tier; SC_BAND_NONE: it sits out */
    uint8_t second_pct;     /* its loudness, percent of the chords' */
    uint8_t chords_drag[2]; /* how late a bar is played, least and most in ms; 0, 0: the lean counts */
    uint8_t bass_drag[2];
    uint8_t drone;          /* the section holds a note too: 0 none, 1 the tonic, 2 the fifth */
    uint8_t drummer_out;    /* the drummer waits until he is asked for */
} sc_band_feel_parts;
extern const sc_band_feel_parts sc_band_style_feel_parts[SC_BAND_STYLE_FEEL_COUNT];
"""


HEADER_TOP = """\
/* GENERATED by tools/bandgen/gen_band_tables.py from the scrubbed band data. Do not
 * edit by hand: change the data and run the tool (see its docstring).
 *
 * Const band tables: comp patterns, bass figures, drum grooves, progressions, style
 * presets, arrangement recipes, rhythm cells, timing lean and the small lookup tables.
 * Read by the band modules in core/src/band/. */
#ifndef SC_BAND_TABLES_H
#define SC_BAND_TABLES_H

#include <stdint.h>

/* Comp step byte: bits 0-3 target (0 = rest), bits 4-6 articulation, bit 7 accent. */
typedef enum {
    SC_BAND_T_REST = 0, SC_BAND_T_CHORD, SC_BAND_T_SHELL, SC_BAND_T_ROOT5, SC_BAND_T_PEDAL,
    SC_BAND_T_TOP, SC_BAND_T_DRONE, SC_BAND_T_DEG_ROOT, SC_BAND_T_DEG_THIRD,
    SC_BAND_T_DEG_FIFTH, SC_BAND_T_COUNT
} sc_band_target;
typedef enum {
    SC_BAND_A_STAB = 0, SC_BAND_A_CHUG, SC_BAND_A_SUS, SC_BAND_A_RING, SC_BAND_A_CHUCK,
    SC_BAND_A_CUT,  /* one step */
    SC_BAND_A_LONG, /* two and a half, or to the next hit */
    SC_BAND_ARTIC_COUNT
} sc_band_artic;
static inline uint8_t sc_band_step_target(uint8_t s) { return (uint8_t)(s & 15u); }
static inline uint8_t sc_band_step_artic(uint8_t s)  { return (uint8_t)((s >> 4) & 7u); }
static inline uint8_t sc_band_step_accent(uint8_t s) { return (uint8_t)(s >> 7); }

/* sc_band_artic_len_pct values for the two lengths that are not a step fraction. */
#define SC_BAND_LEN_TO_NEXT 254  /* held to the next hit or the window end */
#define SC_BAND_LEN_TO_END  255  /* held to the window end */

typedef enum { SC_BAND_CAT_KEYS = 0, SC_BAND_CAT_PLACEMENT, SC_BAND_CAT_DROP } sc_band_category;
enum {
    SC_BAND_PAT_NO_SWING = 1 << 0, /* played straight even in a swung song */
    SC_BAND_PAT_RETARGET = 1 << 1, /* keep the rhythm, re-voice for keys or synth */
    SC_BAND_PAT_DROP     = 1 << 2, /* not meant for keys or synth as written */
    SC_BAND_PAT_LINE     = 1 << 3, /* a tune of single notes: another take leaves the voicings alone */
    SC_BAND_PAT_PARALLEL = 1 << 4, /* one shape moved as a block (sc_band_voice_block), no voice leading */
    SC_BAND_PAT_CONSTANT = 1 << 5  /* and that of the first chord on every root, whatever chord it is */
};

typedef struct sc_band_comp_pattern {
    const char *id, *label;
    uint16_t offset;   /* first step in sc_band_comp_steps */
    uint8_t  div;      /* steps per beat */
    uint8_t  bars;     /* 1 or 2; a two-bar pattern picks its bar from the loop bar */
    uint8_t  steps;    /* div * 4 * bars */
    uint8_t  variants; /* extra grids of `steps` after the main one */
    uint8_t  category; /* sc_band_category */
    uint8_t  flags;    /* SC_BAND_PAT_* */
    int8_t   octave;   /* played this many octaves from the seat's voicing, as far as its engine goes */
} sc_band_comp_pattern;

/* Bass step: flags 0 = rest. */
enum {
    SC_BAND_B_ON = 1, SC_BAND_B_ACCENT = 2, SC_BAND_B_GHOST = 4, SC_BAND_B_HOLD = 8,
    SC_BAND_B_TIE   = 16, /* held, and not struck again while the next note is the same one, tied too */
    SC_BAND_B_TONIC = 32, /* a pedal: the tonic of the key under any chord; iv is not read */
    SC_BAND_B_FIFTH = 64, /* a pedal on the fifth of the key */
    SC_BAND_B_PEDAL = SC_BAND_B_TONIC | SC_BAND_B_FIFTH
};
typedef struct sc_band_bass_step { int8_t iv; uint8_t flags; } sc_band_bass_step;
typedef enum { SC_BAND_GEN_PATTERN = 0, SC_BAND_GEN_WALKING, SC_BAND_GEN_COUNTERLINE } sc_band_bass_gen;
typedef struct sc_band_bass_figure {
    const char *id, *label;
    uint16_t offset;   /* first step in sc_band_bass_steps */
    uint8_t  div, bars, steps; /* 0 for a generated figure */
    uint8_t  generator;        /* sc_band_bass_gen */
} sc_band_bass_figure;

typedef struct sc_band_scale {
    const char *id;
    uint8_t count;
    uint8_t iv[8];
} sc_band_scale;

/* A progression: `count` chords of four slot bytes from sc_band_prog_slots[offset],
 * one bar each, read in `mode` (sc_mode) relative to the song key. */
typedef struct sc_band_progression {
    const char *id;
    uint16_t offset;
    uint8_t  count;
    uint8_t  mode;
} sc_band_progression;

typedef enum { SC_BAND_DEPTH_TRIAD = 0, SC_BAND_DEPTH_SEVENTH, SC_BAND_DEPTH_NINTH } sc_band_depth;
typedef enum { SC_BAND_OVR_AUTO = 0, SC_BAND_OVR_POWER, SC_BAND_OVR_POWER_OCT, SC_BAND_OVR_DOM7 } sc_band_override;
typedef enum { SC_BAND_SWING_STRAIGHT = 0, SC_BAND_SWING_SWING, SC_BAND_SWING_SHUFFLE } sc_band_swing;
typedef enum { SC_BAND_BACK_PAD = 0, SC_BAND_BACK_BOOGIE } sc_band_backing;
typedef enum { SC_BAND_PAD_NONE = 0, SC_BAND_PAD_COMP, SC_BAND_PAD_SUSTAIN } sc_band_pad_role;

typedef struct sc_band_style {
    const char *id, *label;
    uint8_t  default_key;    /* pitch class */
    uint8_t  chord_depth;    /* sc_band_depth */
    uint8_t  chord_override; /* sc_band_override */
    uint8_t  guide_tones;
    uint8_t  swing;          /* sc_band_swing */
    uint8_t  backing;        /* sc_band_backing */
    uint8_t  pad_role;       /* sc_band_pad_role */
    uint16_t prog_offset;    /* into sc_band_style_progs (sc_band_prog_id values) */
    uint8_t  prog_count;
    uint16_t scale_offset;   /* into sc_band_style_scales (sc_band_scale_id values) */
    uint8_t  scale_count;
} sc_band_style;

typedef enum { SC_BAND_TIER_SPARSE = 0, SC_BAND_TIER_GROOVE, SC_BAND_TIER_FULL, SC_BAND_TIER_COUNT } sc_band_tier;
enum { SC_BAND_ENS_BASS = 1, SC_BAND_ENS_COMP = 2, SC_BAND_ENS_PAD = 4, SC_BAND_ENS_DRUMS = 8 };
typedef enum { SC_BAND_LANE_SECOND = 0, SC_BAND_LANE_STAB } sc_band_lane_kind;
#define SC_BAND_NONE 255

/* One arrangement recipe: style + feel variant + density tier -> comp, bass and drum
 * picks. */
typedef struct sc_band_recipe {
    uint8_t style;     /* sc_band_style_id */
    uint8_t feel;      /* sc_band_feel_id */
    uint8_t tier;      /* sc_band_tier */
    uint8_t comp;      /* sc_band_comp_id */
    uint8_t bass;      /* sc_band_bass_id */
    uint8_t ensemble;  /* SC_BAND_ENS_* */
    uint8_t lane_comp; /* extra comp lane pattern, SC_BAND_NONE if none */
    uint8_t lane_kind; /* sc_band_lane_kind, SC_BAND_NONE if none */
    uint8_t drums;     /* sc_band_drum_id, SC_BAND_NONE if the style has no drummer here */
} sc_band_recipe;

typedef struct sc_band_cell {
    const char *id, *label;
    uint16_t offset;   /* into sc_band_cell_ticks */
    uint8_t  count;
} sc_band_cell;

/* Constant timing lean per style, microseconds (+ late): comp, bass, and the two
 * backbeat drum voices (snare, cross-stick). */
typedef struct sc_band_lean {
    uint8_t style;
    int16_t comp_us, bass_us, snare_us, xstick_us;
} sc_band_lean;

/* Drum grooves. A lane is one drum voice's pattern; a lane may run on a finer grid
 * than its groove. Step values are sc_band_drum_hit. */
typedef enum {
    SC_BAND_DV_KICK = 0, SC_BAND_DV_SNARE, SC_BAND_DV_XSTICK, SC_BAND_DV_HH_CLOSED,
    SC_BAND_DV_HH_OPEN, SC_BAND_DV_HH_PEDAL, SC_BAND_DV_RIDE, SC_BAND_DV_CRASH,
    SC_BAND_DV_TOM_LOW, SC_BAND_DV_TOM_MID, SC_BAND_DV_TOM_HI, SC_BAND_DV_TOM_FLOOR, /* fills */
    SC_BAND_DV_COUNT, /* the drum set ends here */
    SC_BAND_DV_CLAP = SC_BAND_DV_COUNT, /* the drummer's own hand */
    SC_BAND_DV_SHAKER, SC_BAND_DV_COWBELL, SC_BAND_DV_CONGA_HI, SC_BAND_DV_CONGA_LOW,
    SC_BAND_DV_CONGA_SLAP, SC_BAND_DV_CLAVE, SC_BAND_DV_TAMBOURINE, /* a second player's */
    SC_BAND_DV_ALL
} sc_band_drum_voice;
/* Hand percussion: played by somebody else than the drummer, so it goes on through his fills. */
#define SC_BAND_IS_PERC(v) ((v) > SC_BAND_DV_CLAP && (v) < SC_BAND_DV_ALL)
typedef enum {
    SC_BAND_HIT_REST = 0, SC_BAND_HIT_ACCENT, SC_BAND_HIT_NORMAL, SC_BAND_HIT_GHOST,
    SC_BAND_HIT_FEATHER, SC_BAND_HIT_COUNT
} sc_band_drum_hit;
typedef enum {
    SC_BAND_FILL_NONE = 0, SC_BAND_FILL_ROCK_TOM, SC_BAND_FILL_FUNK_SNARE,
    SC_BAND_FILL_JAZZ_TOM, SC_BAND_FILL_COUNT
} sc_band_fill;
enum { SC_BAND_DRUM_PRE_SWUNG = 1 << 0 }; /* written on a triplet grid: never swing-warped */

typedef struct sc_band_drum_lane {
    uint16_t offset;   /* first step in sc_band_drum_steps */
    uint8_t  voice;    /* sc_band_drum_voice */
    uint8_t  div;      /* steps per beat */
    uint8_t  steps;    /* div * 4 * bars of the groove (one bar for an overlay lane) */
    uint8_t  vel_pct;  /* scale on the hit velocity, 1..100 */
} sc_band_drum_lane;

/* One-bar extra lanes; the drummer picks one overlay per bar (index 0 is empty). */
typedef struct sc_band_drum_overlay { uint16_t lane_offset; uint8_t lane_count; } sc_band_drum_overlay;

typedef struct sc_band_drum_groove {
    const char *id;
    uint16_t lane_offset;     /* into sc_band_drum_lanes */
    uint8_t  lane_count;
    uint8_t  div;             /* steps per beat of the groove's own grid */
    uint8_t  bars;            /* 1 or 2 */
    uint8_t  fill;            /* sc_band_fill */
    uint8_t  fill_every_bars; /* 0 = the default spacing */
    uint8_t  flags;           /* SC_BAND_DRUM_* */
    uint16_t overlay_offset;  /* into sc_band_drum_overlays */
    uint8_t  overlay_count;
} sc_band_drum_groove;

typedef struct sc_band_bass_limits { uint8_t floor, ceil, root_cap; } sc_band_bass_limits;
typedef struct sc_band_voice_rank { const char *tone; uint8_t rank; } sc_band_voice_rank;

"""

HEADER_BOTTOM = """\
extern const uint8_t sc_band_comp_steps[SC_BAND_COMP_POOL];
extern const sc_band_comp_pattern sc_band_comp_patterns[SC_BAND_COMP_COUNT];
extern const sc_band_bass_step sc_band_bass_steps[SC_BAND_BASS_POOL];
extern const sc_band_bass_figure sc_band_bass_figures[SC_BAND_BASS_COUNT];
extern const sc_band_scale sc_band_scales[SC_BAND_SCALE_COUNT];
extern const uint8_t sc_band_prog_slots[SC_BAND_PROG_POOL][4];
extern const sc_band_progression sc_band_progressions[SC_BAND_PROG_COUNT];
extern const uint8_t sc_band_style_progs[SC_BAND_STYLE_PROG_POOL];
extern const uint8_t sc_band_style_scales[SC_BAND_STYLE_SCALE_POOL];
extern const sc_band_style sc_band_styles[SC_BAND_STYLE_COUNT];
extern const char *const sc_band_feel_names[SC_BAND_FEEL_COUNT];
extern const sc_band_recipe sc_band_recipes[SC_BAND_RECIPE_COUNT];
extern const uint16_t sc_band_cell_ticks[SC_BAND_CELL_POOL];
extern const sc_band_cell sc_band_cells[SC_BAND_CELL_COUNT];
extern const sc_band_lean sc_band_leans[SC_BAND_LEAN_COUNT];
extern const uint8_t sc_band_drum_steps[SC_BAND_DRUM_POOL];
extern const sc_band_drum_lane sc_band_drum_lanes[SC_BAND_DRUM_LANE_COUNT];
extern const sc_band_drum_overlay sc_band_drum_overlays[SC_BAND_DRUM_OVERLAY_COUNT];
extern const sc_band_drum_groove sc_band_drum_grooves[SC_BAND_DRUM_COUNT];
extern const uint8_t sc_band_drum_hit_pct[5];      /* velocity per sc_band_drum_hit */
extern const uint8_t sc_band_artic_len_pct[SC_BAND_ARTIC_COUNT]; /* % of a step */
extern const uint8_t sc_band_vel_tier_pct[3];      /* ghost, normal, accent */
extern const uint16_t sc_band_swing_permille[3];   /* sc_band_swing */
extern const uint8_t sc_band_energy_tier[3];       /* chill, groove, drive -> sc_band_tier */
extern const uint8_t sc_band_tier_vel_pct[3];      /* velocity scale per sc_band_tier */
extern const sc_band_bass_limits sc_band_bass_range; /* MIDI notes */
extern const sc_band_voice_rank sc_band_voice_order[SC_BAND_VOICE_ORDER_COUNT];

#endif
"""


def write_outputs(o: Out, header: str) -> None:
    h = [HEADER_TOP]
    h.extend(line + "\n" for line in o.h)
    for k, v in o.counts.items():
        h.append(f"#define {k} {v}\n")
    h.append("\n")
    h.extend(line + "\n" for line in o.tail)
    h.append(HEADER_BOTTOM)
    c = ["/* GENERATED by tools/bandgen/gen_band_tables.py from the scrubbed band data. "
         "Do not\n * edit by hand. */\n#include \"band_tables.h\"\n\n"]
    c.extend(line + "\n" for line in o.c)
    for path, text in ((OUT_H, "".join(h)), (OUT_C, "".join(c)), (OUT_NEW, header)):
        path.write_text(text, encoding="utf-8", newline="\n")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--in", dest="inp", required=True,
                    help="folder holding the scrubbed JSON tables")
    ap.add_argument("--check", action="store_true",
                    help="generate in memory and report, write nothing")
    ap.add_argument("--feels", help="folder with feels.json and fills.json (default: the --in "
                    "folder, if it has them)")
    ap.add_argument("--styles", help="folder with order.txt and a file for every style after the first 31; "
                    "the folder feels beside it is read too")
    args = ap.parse_args()
    folder = Path(args.inp)
    if not folder.is_dir():
        print(f"error: {folder} is not a folder", file=sys.stderr)
        return 2
    try:
        o = generate(folder, Path(args.feels) if args.feels else None, Path(args.styles) if args.styles else None)
        header = o.new.header()  # it checks too, so --check needs it as well
    except (GenError, StyleError, drum_feels.FeelError, OSError, KeyError, ValueError, TypeError) as e:
        print(f"error: {e}", file=sys.stderr)
        return 1
    if o.report:
        if args.check:
            print("what plays, hits per groove and tier:")
            print("\n".join(o.report.lines))
        for n in o.report.notes if args.check else []:
            print(f"note: {n}")
        for e in o.report.errors:
            print(f"error: {e}", file=sys.stderr)
        print(f"feels: {len(o.report.errors)} errors, {len(o.report.notes)} notes")
        if o.report.errors:
            return 1
    n = {name: count for name, count, _ in o.summary}
    for name, v in (("comps", n["comp patterns"]), ("bass figures", n["bass figures"]), ("grooves", n["drum grooves"])):
        if v > 254:  # sc_feel.pattern is a byte, 0 is the placeholder
            print(f"error: {v} {name}, a song can name 254", file=sys.stderr)
            return 1
    if not args.check:
        write_outputs(o, header)
        for n in o.new.notes:
            print(f"note: {n}")
    print("band tables:")
    for name, count, nbytes in o.summary:
        extra = f", {nbytes} bytes" if nbytes else ""
        print(f"  {name:32s} {count:5d}{extra}")
    if args.styles:
        print("for the top of tests/test_band_tables.c:")
        k = o.counts
        for name, v in (("COMP", n["comp patterns"]), ("COMP_POOL", k["SC_BAND_COMP_POOL"]),
                        ("BASS", n["bass figures"]), ("BASS_POOL", k["SC_BAND_BASS_POOL"]),
                        ("STYLE", n["styles"]), ("RECIPE", n["arrangement recipes"]),
                        ("FEEL", n["arrangement feel variants"]), ("DRUM", n["drum grooves"]),
                        ("DRUM_LANES", n["drum lanes"]), ("DRUM_POOL", k["SC_BAND_DRUM_POOL"]),
                        ("STYLE_FEELS", n["style feels"]), ("FILL", k["SC_BAND_FILL_DEF_COUNT"]),
                        ("FILL_LANES", k["SC_BAND_FILL_LANE_COUNT"]), ("FILL_POOL", k["SC_BAND_FILL_POOL"]),
                        ("FILL_IDS", k["SC_BAND_FILL_ID_COUNT"])):
            print(f"#define EXPECT_{name} {v}")
    print(f"wrote {OUT_C.relative_to(ROOT)} and {OUT_H.relative_to(ROOT)}"
          if not args.check else "check only: nothing written")
    return 0


if __name__ == "__main__":
    sys.exit(main())
