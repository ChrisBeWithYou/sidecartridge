#!/usr/bin/env python3
"""Generate the progressions of the styles from one text file per style:

    core/src/band_style_progs.c and .h       what the engine needs
    tools/stylenotes/style_prog_notes.c      a sentence on each, for whoever wants to show it

The generated files are committed; the text files are private and not needed to build. This tool
never runs as part of the build. Run it by hand when a text file changes, with a build of
sc_prog_read at hand (it comes with SC_BUILD_TOOLS, which is on by default):

    python tools/bandgen/gen_style_progs.py --in <folder with the text files> --reader <sc_prog_read>

--check validates and prints the summary without writing. Files that start with "_" are left out.

The chord lines are those of a song file, and the song library reads them: this script hands
every block to sc_prog_read and copies the packed chords that come back. It never takes a chord line
apart to find out what chord it is. Styles, feels, tempo ranges and the ids of the general list come
from the same program, so they are the engine's own.

What stops it: an unknown style, a field that is missing, twice or out of order, an id that is
malformed or taken, a name or note that is too long, a number with a zero in front, a tempo outside the range of the first feel,
lengths that do not add up to the bars, a chord the reader refuses, warns about or names
differently from its comment, a triplet feel with a push or a length that is no whole beat, not
exactly one start block, a form that is not in FORMS or does not fit the chords, a section without its
comment line, a form on a start block (but the 12-bar AAB), a feel nobody lists, two equal blocks or names, and an id that the
committed table has and the text files no longer do. Songs store ids, so one that shipped stays;
--drop ID takes one out all the same.

tests/test_gen_style_progs.py tries this script on broken files.

Standard library only. The output depends on the text files alone.
"""
from __future__ import annotations

import argparse
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OUT_C = ROOT / "core" / "src" / "band_style_progs.c"
OUT_H = ROOT / "core" / "src" / "band_style_progs.h"
OUT_NOTES = ROOT / "tools" / "stylenotes" / "style_prog_notes.c"
BRANDCHECK = ROOT / "tools" / "brandcheck" / "brandcheck.py"

FIELDS = ["name", "key", "tempo", "bars", "feels", "start", "note"]
MODES = ["major", "minor", "dorian", "mixolydian", "phrygian", "lydian", "harmonic-minor", "melodic-minor",
         "locrian"]  # sc_mode order
ID_MAX, NAME_MAX, NOTE_MAX, LINE_MAX = 40, 24, 160, 255
CHORDS_MAX, BARS_MAX, FEELS_MAX = 32, 32, 4
# "form = A8 A8 B8 A8", which may be left out: the letters and the bars a style's progression can have
FORMS = {"AABA": [(8, 8, 8, 8), (4, 4, 4, 4)], "ABAB": [(8, 8, 8, 8), (4, 4, 4, 4)], "AAB": [(4, 4, 4), (8, 8, 8)],
         "AB": [(4, 4), (8, 8), (16, 16)], "ABAC": [(8, 8, 8, 8), (4, 4, 4, 4)],
         "AABB": [(4, 4, 4, 4), (8, 8, 8, 8)], "ABC": [(4, 4, 8), (8, 8, 16)]}
START_FORM = "A4 A4 B4"  # the one form a style may open with
NUMBER = r"(?:0|[1-9][0-9]*)"  # "08" is no number: in C a leading zero means octal
PUSH_16THS = [0, 1, 2, 4]  # sc_push
FLAG_INVALID = 128  # SC_HF_INVALID
TRIPLET_PARTS = 1 | 2  # what sc_prog_read says of a feel: chords, bass; drums alone (4) do not count


class Facts:
    """What the engine says about styles."""

    def __init__(self, reader: str) -> None:
        self.styles: dict[str, dict[int, tuple[int, int]]] = {}
        self.defaults: dict[str, set[int]] = {}
        self.triplet: dict[str, set[int]] = {}  # feels whose chords or bass are: no chord may change inside a beat
        self.general: set[str] = set()
        style = ""
        for line in run(reader, "--facts"):
            kind, *rest = line.split()
            if kind == "general":
                self.general.add(rest[0])
            elif kind == "style":
                style = rest[0]
                self.styles[style], self.triplet[style] = {}, set()
                self.defaults[style] = {int(rest[1]), int(rest[2])}
            elif kind == "feel":
                k, lo, hi, next_lo, next_hi, parts = map(int, rest)
                # a feel may have newer parts for another range: stay where both agree
                self.styles[style][k] = (max(lo, next_lo), min(hi, next_hi))
                if parts & TRIPLET_PARTS:
                    self.triplet[style].add(k)


def run(reader: str, arg: str) -> list[str]:
    r = subprocess.run([reader, arg], capture_output=True, text=True, encoding="utf-8")
    if r.returncode:
        raise SystemExit(f"error: {reader}: {r.stderr.strip()}")
    return r.stdout.splitlines()


def parse(path: Path, errs: list[str]) -> tuple[str | None, list[dict]]:
    style, blocks, cur, comment = None, [], None, ""
    for n, raw in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        line = raw.rstrip()
        if len(line) > LINE_MAX:
            errs.append(f"line {n}: longer than {LINE_MAX} characters")
        if not line.isascii() or not line.isprintable():
            errs.append(f"line {n}: not plain ASCII")
        if not line.strip() or line.lstrip().startswith("#"):
            comment = line.strip()  # the line above a chord may name its section
            continue
        above, comment = comment, ""
        m = re.fullmatch(r"\[progression (\S+)\]", line)
        if m:
            cur = {"id": m.group(1), "fields": [], "chords": [], "above": []}
            blocks.append(cur)
            continue
        m = re.fullmatch(r"([a-z]+) = (.*)", line)
        if not m:
            errs.append(f"line {n}: not understood: {line[:60]}")
            continue
        key, value = m.groups()
        if key == "style" and cur is None:
            if style is not None:
                errs.append(f"line {n}: a second style line")
            style = value.strip()
        elif cur is None:
            errs.append(f"line {n}: {key} before the first block")
        elif key == "chord":
            body, sep, symbol = value.partition(" # ")
            if not sep:
                errs.append(f"line {n}: chord without its ' # symbol' comment")
            cur["chords"].append((n, body.strip(), symbol.strip()))
            cur["above"].append(above)
        else:
            if cur["chords"]:
                errs.append(f"line {n}: {key} after the chords")
            cur["fields"].append((key, value.strip()))
    return style, blocks


def check_block(style: str, b: dict, facts: Facts, errs: list[str]) -> bool:
    """Everything that can be said without reading the chords. False: not fit to be read."""
    pid = b["id"]
    before = len(errs)

    def err(msg: str) -> None:
        errs.append(f"{pid}: {msg}")

    if not re.fullmatch(re.escape(style) + r"_[a-z0-9_]+", pid) or len(pid) > ID_MAX:
        err(f"an id is the style's, '_', then a-z 0-9 _, at most {ID_MAX} characters")
    if re.search(r"_\d+$", pid):
        err("no plain numbering in an id")
    if pid in facts.general:
        err("the general list has this id")
    f = b["f"] = dict(b["fields"])
    at = FIELDS.index("feels")
    if [k for k, _ in b["fields"]] != (FIELDS[:at] + ["form"] + FIELDS[at:] if "form" in f else FIELDS):
        err(f"fields must be, once and in this order: {' '.join(FIELDS)}; form may stand before feels")
        return False
    if not 1 <= len(f["name"]) <= NAME_MAX or "#" in f["name"]:
        err(f"a name has 1 to {NAME_MAX} characters and no '#' (this one {len(f['name'])})")
    if not 1 <= len(f["note"]) <= NOTE_MAX or re.search(r"(^|\s)#", f["note"]):
        err(f"a note has 1 to {NOTE_MAX} characters, and '#' only as a sharp sign")
    km = re.fullmatch(r"[A-G][b#]? (\S+)", f["key"])
    if not km or km.group(1) not in MODES:
        err(f"key not understood: {f['key']}")
    if f["start"] not in ("yes", "no"):
        err("start must be yes or no")

    if "form" in f:
        parts = re.findall(rf"([A-C])({NUMBER})(?: |$)", f["form"])
        if " ".join(x + y for x, y in parts) != f["form"] or \
                tuple(int(y) for _, y in parts) not in FORMS.get("".join(x for x, _ in parts), []):
            err(f"no form a style's progression can have: {f['form']}")
        if f["start"] == "yes" and f["form"] != START_FORM:
            err(f"a style opens with a loop, or with {START_FORM}, not with another form")

    ranges = facts.styles[style]
    b["listed"] = []
    if f["feels"] == "all":
        b["listed"] = sorted(ranges)
    elif re.fullmatch(rf"{NUMBER}(,{NUMBER})*", f["feels"]):
        b["listed"] = [int(x) for x in f["feels"].split(",")]
    else:
        err(f"feels not understood: {f['feels']}")
    if len(set(b["listed"])) != len(b["listed"]) or len(b["listed"]) > FEELS_MAX:
        err("a feel is listed twice, or there are too many")
    for x in b["listed"]:
        if x not in ranges:
            err(f"the style has no feel {x}")
    if not re.fullmatch(NUMBER, f["tempo"]):
        err("tempo must be a whole number without a zero in front")
    elif b["listed"] and b["listed"][0] in ranges:
        lo, hi = ranges[b["listed"][0]]
        if not lo <= int(f["tempo"]) <= hi:
            err(f"tempo {f['tempo']} is outside {lo}-{hi} of feel {b['listed'][0]}")
    if not re.fullmatch(NUMBER, f["bars"]) or not 1 <= int(f["bars"]) <= BARS_MAX:
        err(f"bars must be 1 to {BARS_MAX}, without a zero in front")
    if not 1 <= len(b["chords"]) <= CHORDS_MAX:
        err(f"{len(b['chords'])} chords; 1 to {CHORDS_MAX} allowed")
    for n, body, _ in b["chords"]:  # how a line is written; what it means is for the reader
        if not re.match(r"[b#]?[1-7] ", body):
            err(f"line {n}: a chord line starts with its degree")
        for need in ("triad=", "seventh=", "length="):
            if need not in body:
                err(f"line {n}: {need} is missing")
        if "top=" in body or "top-octave=" in body:
            err(f"line {n}: leave out top= and top-octave=")
    return len(errs) == before


def song_text(b: dict) -> str:
    form = f"form = {b['f']['form']}\n" if "form" in b["f"] else ""
    return (f"@@ {b['id']}\nsidecartridge song 1.5\ntempo = {b['f']['tempo']}\nkey = {b['f']['key']}\n[chords]\n"
            + "".join(f"chord = {body}\n" for _, body, _ in b["chords"]) + form + "end\n")


def read_chords(reader: str, blocks: list[dict]) -> dict[str, list[str]]:
    with tempfile.TemporaryDirectory() as t:
        path = Path(t) / "blocks.txt"
        path.write_text("".join(map(song_text, blocks)), encoding="utf-8", newline="\n")
        out: dict[str, list[str]] = {}
        for line in run(reader, str(path)):
            if line.startswith("@@ "):
                here = out.setdefault(line[3:], [])
            else:
                here.append(line)
        return out


def check_chords(b: dict, said: list[str], triplets: set[int], errs: list[str], notes: list[str]) -> None:
    pid = b["id"]
    packed = []
    marks = b["marks"] = [0] * len(b["chords"])  # sc_chord.section
    for line in said:
        kind, rest = line.split(" ", 1)
        if kind in ("error", "warning"):  # it skips what it does not know with a warning
            errs.append(f"{pid}: the song reader: line {rest}")
        elif kind == "song":
            b["root"], b["mode"] = map(int, rest.split()[:2])
        elif kind == "chord":
            *numbers, symbol = rest.split(" ", 13)
            packed.append((list(map(int, numbers)), symbol))
        elif kind == "section":
            chord, letter, _ = map(int, rest.split())
            marks[chord] = letter
            if not re.fullmatch(rf"# {'ABC'[letter - 1]}[1-9]?", b["above"][chord]):
                errs.append(f"{pid}: line {b['chords'][chord][0]}: a section needs a comment line above it, "
                            f"'# {'ABC'[letter - 1]}'")
    b["packed"] = packed
    if len(packed) != len(b["chords"]):
        errs.append(f"{pid}: {len(packed)} chords came back for {len(b['chords'])}")
        return
    if b["mode"] != MODES.index(b["f"]["key"].split()[1]):
        errs.append(f"{pid}: the mode came back as another")
    triplet = bool(triplets & set(b["listed"]))
    total = 0
    for i, ((n, _, want), (c, got)) in enumerate(zip(b["chords"], packed)):
        push, length, valid, flags = c[4], c[7], c[8], c[12]
        total += length
        if want != got:
            errs.append(f"{pid}: line {n}: the comment says {want}, the engine {got}")
        if not valid or flags & FLAG_INVALID:
            errs.append(f"{pid}: line {n}: no valid chord")
        if length == 0:
            errs.append(f"{pid}: line {n}: a chord without a length")
        if triplet and (length % 4 or push):
            errs.append(f"{pid}: line {n}: with a triplet feel lengths are whole beats and nothing is pushed")
        if PUSH_16THS[push] >= packed[i - 1][0][7]:
            notes.append(f"{pid}: line {n}: the push takes all of the chord before it")
        if push and i == 0:
            notes.append(f"{pid}: the first chord is pushed (it sounds at the end of the loop)")
    if total != int(b["f"]["bars"]) * 16:
        errs.append(f"{pid}: the lengths add up to {total} 16ths, {b['f']['bars']} bars have "
                    f"{int(b['f']['bars']) * 16}")
    # the same music in any key: root and bass from the key's root, what is stated, length, push
    b["shape"] = [((c[9] - b["root"]) % 12, (c[10] - b["root"]) % 12, c[11], c[7], c[4]) for c, _ in packed]


def check_file(style: str, blocks: list[dict], facts: Facts, errs: list[str], notes: list[str]) -> None:
    starts = [b for b in blocks if b["f"]["start"] == "yes"]
    if len(starts) != 1:
        errs.append(f"exactly one block has start = yes; found {len(starts)}")
    for b in starts:
        for x in sorted(facts.defaults[style] - set(b["listed"])):
            errs.append(f"{b['id']}: the start block does not list feel {x}, which the style starts with")
    for x in sorted(set(facts.styles[style]) - {x for b in blocks for x in b["listed"]}):
        errs.append(f"no block lists feel {x}")
    for i, b in enumerate(blocks):
        for a in blocks[:i]:
            if a["f"]["name"] == b["f"]["name"]:
                errs.append(f"{b['id']}: the same name as {a['id']}")
            x, y = a.get("shape"), b.get("shape")
            if not x or not y or len(x) != len(y):
                continue
            if x == y:
                errs.append(f"{b['id']}: the same chords as {a['id']}")
            elif any(x[k:] + x[:k] == y for k in range(1, len(x))):
                notes.append(f"{b['id']}: {a['id']} begun at another chord")


def c_str(s: str) -> str:
    """A C string. No two question marks stay together: "??/" and its like are other characters in C11."""
    s = s.replace("\\", "\\\\").replace('"', '\\"')
    return '"' + re.sub(r"\?(?=\?)", r"?\\", s) + '"'


def id_hash(blocks: list[dict]) -> int:
    h = 2166136261
    for c in "".join(b["id"] + "\n" for b in blocks).encode("ascii"):
        h = (h ^ c) * 16777619 & 0xFFFFFFFF
    return h


HEADER = """/* GENERATED by tools/bandgen/gen_style_progs.py. Do not edit by hand. */
"""


def header_text(blocks: list[dict], chords: int) -> str:
    return HEADER + f"""/*
 * The progressions of the styles: every style has a set of its own, apart from the general list in
 * band_tables.h. Read them through sc_style_prog_*() in sc.h. A song stores the id, never a number,
 * so rows may be added anywhere; an id stays for ever and always means the same progression. */
#ifndef BAND_STYLE_PROGS_H
#define BAND_STYLE_PROGS_H

#include "band_tables.h"
#include "sc/sc.h"

#define SC_BAND_SPROG_COUNT  {len(blocks)}
#define SC_BAND_SPROG_CHORDS {chords}
#define SC_BAND_SPROG_HASH   0x{id_hash(blocks):08X}u /* of the ids in order; the table of notes has it too */

typedef struct sc_band_sprog {{
    char     id[{ID_MAX + 1}];
    char     name[{NAME_MAX + 1}];
    uint8_t  style;          /* sc_band_style_id */
    uint8_t  chord_count;
    uint16_t chord_offset;   /* into sc_band_sprog_chords */
    uint16_t tempo_bpm;
    uint8_t  bars;
    uint8_t  key_root, key_mode;
    uint8_t  start;          /* 1: the one its style opens with */
    uint8_t  feel_count;
    uint8_t  feels[SC_STYLE_PROG_FEELS]; /* the best one first */
}} sc_band_sprog;

typedef struct sc_band_sprog_set {{ uint16_t first, count; }} sc_band_sprog_set;

extern const sc_chord sc_band_sprog_chords[SC_BAND_SPROG_CHORDS];
extern const sc_band_sprog sc_band_sprogs[SC_BAND_SPROG_COUNT]; /* a style's own together, best first */
extern const sc_band_sprog_set sc_band_sprog_sets[SC_BAND_STYLE_COUNT];

#endif
"""


def tables_text(order: list[str], blocks: list[dict]) -> str:
    out = [HEADER, '#include "band_style_progs.h"\n\n', "/* slot bytes, push, top note (free), its octave, section that starts here, 16ths */\n",
           "const sc_chord sc_band_sprog_chords[SC_BAND_SPROG_CHORDS] = {\n"]
    for b in blocks:
        out.append(f"    /* {b['id']} */\n")
        for (c, symbol), mark in zip(b["packed"], b["marks"]):
            slot = ", ".join(f"0x{x:02X}" for x in c[:4])
            out.append(f"    {{ {{ {slot} }}, {c[4]}, {c[5]}, {c[6]}, {mark}, {c[7]} }}, /* {symbol} */\n")
    out.append("};\n\nconst sc_band_sprog sc_band_sprogs[SC_BAND_SPROG_COUNT] = {\n")
    at = 0
    for b in blocks:
        f = b["f"]
        out.append(f"    {{ {c_str(b['id'])}, {c_str(f['name'])},\n"
                   f"      SC_BAND_STYLE_{b['style'].replace('-', '_')}, {len(b['packed'])}, {at}, {int(f['tempo'])}, "
                   f"{int(f['bars'])}, {b['root']}, {b['mode']}, {int(f['start'] == 'yes')}, {len(b['listed'])}, "
                   f"{{ {', '.join(map(str, b['listed']))} }} }},\n")
        at += len(b["packed"])
    out.append("};\n\nconst sc_band_sprog_set sc_band_sprog_sets[SC_BAND_STYLE_COUNT] = {\n")
    at = 0
    for style in order:
        n = sum(b["style"] == style for b in blocks)
        out.append(f"    [SC_BAND_STYLE_{style.replace('-', '_')}] = {{ {at}, {n} }},\n")
        at += n
    out.append("};\n")
    return "".join(out)


def notes_text(blocks: list[dict]) -> str:
    out = [HEADER, '#include "style_prog_notes.h"\n\n#include "sc/sc.h"\n\n#include <stddef.h>\n\n',
           f"#define COUNT {len(blocks)}\n\n",
           "/* in the order of the engine's table */\nstatic const char *const k_note[COUNT] = {\n"]
    for b in blocks:
        out.append(f"    /* {b['id']} */\n    {c_str(b['f']['note'])},\n")
    out.append(f"""}};

const char *style_prog_note(int prog)
{{
    return prog >= SC_STYLE_PROG_FIRST && prog < SC_STYLE_PROG_FIRST + COUNT
         ? k_note[prog - SC_STYLE_PROG_FIRST] : NULL;
}}

uint32_t style_prog_notes_hash(void) {{ return 0x{id_hash(blocks):08X}u; }}
""")
    return "".join(out)


def shipped_ids() -> list[str]:
    if not OUT_C.exists():
        return []
    return re.findall(r'^    \{ "([^"]+)", "', OUT_C.read_text(encoding="utf-8"), re.M)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--in", dest="inp", required=True, action="append",
                    help="folder with one text file per style; may be given again for more styles")
    ap.add_argument("--more", type=Path, help="folder with files that go on where a style's file ends")
    ap.add_argument("--reader", required=True, help="the sc_prog_read of a build")
    ap.add_argument("--check", action="store_true", help="validate and report, write nothing")
    ap.add_argument("--drop", action="append", default=[], metavar="ID", help="an id that may go though it shipped")
    args = ap.parse_args()

    args.reader = str(Path(args.reader).resolve())
    facts = Facts(args.reader)
    files: dict[str, Path] = {}
    more: dict[str, Path] = {}
    for p in sorted(args.more.glob("*.txt")) if args.more else []:
        more[p.stem] = p
    for p in (p for folder in args.inp for p in sorted(Path(folder).glob("*.txt")) if not p.name.startswith("_")):
        if p.stem in files:
            raise SystemExit(f"error: {p.name} is in two folders")
        files[p.stem] = p
    bad = 0
    notes: list[str] = []
    everything: list[dict] = []
    seen: dict[str, str] = {}

    def report(name: str, errs: list[str]) -> None:
        nonlocal bad
        bad += len(errs)
        for e in errs:
            print(f"error: {name}: {e}", file=sys.stderr)

    report("the folder", [f"{s}.txt is no style's" for s in (*files, *more) if s not in facts.styles]
           + [f"{s}.txt is missing" for s in facts.styles if s not in files])
    order = [s for s in facts.styles if s in files]  # the engine's order
    for style in order:
        errs: list[str] = []
        blocks = []
        for path in (files[style], more.get(style)):
            if path:
                named, found = parse(path, errs)
                blocks += found
                if named != style:
                    errs.append(f"the style line of {path.name} says {named}")
        fit = all([check_block(style, b, facts, errs) for b in blocks]) and not errs
        for b in blocks:
            b["style"] = style
            if b["id"] in seen:
                errs.append(f"{b['id']}: {seen[b['id']]} has this id")
            seen[b["id"]] = style
        if fit:  # a line that is not understood could swallow the ones after it
            said = read_chords(args.reader, blocks) if blocks else {}
            for b in blocks:
                check_chords(b, said.get(b["id"], []), facts.triplet[style], errs, notes)
            check_file(style, blocks, facts, errs, notes)
        report(files[style].name, errs)
        everything += blocks
    report("the table", [f"{x} has shipped and is gone (--drop {x} if it has to)" for x in shipped_ids()
                         if x not in seen and x not in args.drop])
    for n in notes:
        print(f"note: {n}")
    if bad:
        print(f"{bad} errors, nothing written", file=sys.stderr)
        return 1

    chords = sum(len(b["packed"]) for b in everything)
    print(f"{len(order)} styles, {len(everything)} progressions, {chords} chords; longest id "
          f"{max(len(b['id']) for b in everything)}, longest name {max(len(b['f']['name']) for b in everything)}, "
          f"notes {sum(len(b['f']['note']) + 1 for b in everything)} bytes")
    if args.check:
        print("check only: nothing written")
        return 0
    OUT_NOTES.parent.mkdir(exist_ok=True)
    for path, text in ((OUT_H, header_text(everything, chords)), (OUT_C, tables_text(order, everything)),
                       (OUT_NOTES, notes_text(everything))):
        path.write_text(text, encoding="utf-8", newline="\n")
        print(f"wrote {path.relative_to(ROOT)}")
    return subprocess.run([sys.executable, str(BRANDCHECK), str(OUT_H), str(OUT_C), str(OUT_NOTES)]).returncode


if __name__ == "__main__":
    sys.exit(main())
