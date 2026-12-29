"""The styles added after the first 31, for gen_band_tables.py: one JSON file holds all of a style.

The folder has order.txt (one style id a line, in the order they are shown; new ones at the end)
and ID.json for each. A file is turned into what the other tables look like and appended to them, so
nothing that was there before moves. What the hand-written C needs beside the band tables (fullness,
effect amounts, width, measured loudness, moves) goes into core/src/band_new_styles.h as macros, which
band_players.c, band_takes.c, sc_amounts.c and sc_stereo.c append to their own tables.

    id, label          the style's id for ever; the name on the screen
    key                C D E F G A B: the key it opens in
    depth, richness    triad | seventh | ninth; 0 to 2, how full the players voice a chord
    progressions       ids of the general list
    leadScales         ids of scales.json
    section            true: a pad or strings is in the usual lineup
    feels              1 to 4, the first is "default". As in feels.json, but every one of them says its
                       chords, bass and drums, and its swing and lean count from the first feel on.
                       "lane": a second chords pattern, for a second keys player who is seated by hand
                       "second": {"comp": [sparse, groove, full], "level": percent}: a second chords
                       part that is there from the start; "drag", "drone", "drummer": see check_parts
                       in drum_feels.py
    plain              the groove of the plain drummer (its groove has "plain": true), or null
    effects            echo [chords section arp lead], ensemble [section chords],
                       tone [chords section arp, bars of a sweep], room [chords section arp lead drums],
                       width; all 0 to 100, but for the sweep: 0 to 32. May have "pump" and "swell"; a feel may
                       have them too, and then they are used in place of the style's:
                         pump   {"chords" "section" "bass" "arp" "lead": 0 to 100, those left out 0,
                                "release": percent of a beat, 10 to 200, "kicks": "groove" | "four"}
                         swell  {"chords" | "section": {"from": level, "to": level (0 to 100), "over": "chord" |
                                "loop" | beats, "turn": percent, "curve": "even" | "late" | "early"}}
    loud               {"comp": {id: n}, "bass": {id: n}} for its new patterns, from sc_loudness
    trim               {"comp": {id: x}, "bass": {id: x}}: plays x times as loud as the measurement makes it, where
                       it comes out wrong in the band (test_band_play)
    sounds             read by the generator of sc_style_sounds.h
    newComp newBass cells grooves   as in feels.json
    fills              fills of the style's own, named by its grooves: see written_fills.py
    moves              what another take may change, for every new pattern but the plain groove:
                       {"comp": {id: [MOVE...]}, "bass": {...}, "drums": {...}}, a MOVE being
                       ["any" | "end", EDIT, up to three EDITs]: in any bar, or at the end of a phrase.
                       Steps count from 1 inside one bar. An EDIT is, for
                         comp   [step, target, articulation, accent 0|1]  or [step, "-"]: left out
                         bass   [16th, semitones above the root | "approach", "g"|"n"|"a"]  or [16th, "-"]
                         drums  [voice, step, "n"|"a"|"g" | "-"], or ["open", step] for an open hat
                                instead of the closed one; steps are 16ths, or 8th triplets.
                                [voice, step, "n"|"a"|"g", ROLL]: the hit as a roll, one of 2 3 4 6 t s
                                and u or d for its ramp: "4u", or f for a flam; without a ROLL the hit is a single one
                                A drum of the kit, clap ... conga_slap too; never a clave that is
                                the timeline

The folder "feels" beside it has ID.json for a style some of whose feels sound different:

    style              its id
    feels              {feel id: {"effects": {...}, "sounds": {...}, "plain": groove}}: "plain" is a plain
                       drummer of its own; "effects" any of echo, ensemble, tone, room (null
                       leaves an amount as the style has it) and width; for chip, fm, wave, sid, quad six
                       names as in the style's sounds, "=" for the style's and "-" for the role's own voice
    newFeels           for one of the first styles only: rows as in feels.json that go after those it has,
                       with newComp newBass cells grooves fills moves loud as above

samples.json beside this file has worked examples in the same form, which no style plays; they come after
everything of the styles.

Standard library only."""
from __future__ import annotations

import json
import re
from pathlib import Path

from drum_feels import FeelError, is_drone, roll_code

NATURALS = "CDEFGAB"
KEYS = {"id", "label", "key", "depth", "richness", "progressions", "leadScales", "section", "feels", "plain",
        "effects", "loud", "moves", "sounds", "newComp", "newBass", "cells", "grooves", "fills", "note", "trim"}
LOOK_KEYS = {"style", "note", "newFeels", "newComp", "newBass", "cells", "grooves", "fills", "moves", "loud", "trim",
             "feels"}
ENGINES = ["chip", "fm", "wave", "sid", "quad"]
ROLES = ["CHORDS", "SECTION", "BASS", "ARP", "LEAD", "DRUMS"]
EFFECTS = {"echo": 4, "ensemble": 2, "tone": 4, "room": 5}
TIERS = ["sparse", "groove", "full"]
PUMPED = ("chords", "section", "bass", "arp", "lead")
CURVES = ("even", "late", "early")
LOUD_UNKNOWN = 170  # until it is measured
MOVES_MAX, ANY_MIN, END_MIN = 12, 4, 1  # of one pattern
TARGET = {"chord": 1, "shell": 2, "root5": 3, "pedal": 4, "top": 5, "low": 10, "mid": 11, "low2": 12, "pair": 13}
ARP_TARGET = 15  # SC_BAND_T_ARP: the whole chord on one voice (core/src/sc_arp.h)
TARGET["arp"] = ARP_TARGET
ARTIC = {"stab": 0, "chug": 1, "sus": 2, "ring": 3, "chuck": 4, "cut": 5, "long": 6}
VOICE = {"kick": "KICK", "snare": "SNARE", "xstick": "XSTICK", "hat": "HH_CLOSED", "open": "HH_OPEN",
         "ride": "RIDE", "tom_hi": "TOM_HI", "tom_mid": "TOM_MID",
         "clap": "CLAP", "shaker": "SHAKER", "tambourine": "TAMBOURINE", "cowbell": "COWBELL",
         "clave": "CLAVE", "conga_hi": "CONGA_HI", "conga_low": "CONGA_LOW", "conga_slap": "CONGA_SLAP"}
SAMPLES = Path(__file__).resolve().parent / "samples.json"  # worked examples, behind everything else
HIT = {"n": "NORMAL", "a": "ACCENT", "g": "GHOST"}


# Patterns any style may name without having them in its own file, and their measured loudness. They come
# before those of the styles and have no moves: another take turns the voicings.
SHARED_COMP = {
    "arp_chord": {"label": "Fast arpeggio, one chord a bar", "div": 1, "bars": 1, "hits": [[1, "arp", "sus", 0]]},
}
SHARED_LOUD = {"arp_chord": 128}


class StyleError(ValueError):
    pass


def ident(s: str) -> str:
    return re.sub(r"[^A-Za-z0-9]+", "_", s)


class NewStyles:
    """Attributes named as the parts of feels.json they are added to, and `styles`, `recipes`."""

    def __init__(self, folder: Path | None, looks: Path | None = None) -> None:
        self.comp, self.bass, self.cells, self.grooves, self.fills = {}, {}, {}, {}, {}
        self.styles, self.recipes, self.feels, self.plain = {}, {}, {}, {}
        self.files: list[dict] = []
        self.looks: list[dict] = []
        self.more_feels: dict[str, list] = {}  # for one of the first styles, after those it has
        self.feel_ids: dict[str, list[str]] = {}
        self.notes: list[str] = []
        self.samples = {"grooves": {}, "newBass": {}, "loud": {"bass": {}}}
        if folder is None:
            return
        self.comp.update(SHARED_COMP)
        with SAMPLES.open(encoding="utf-8") as f:
            self.samples = json.load(f)
        order = [x.strip() for x in (folder / "order.txt").read_text(encoding="utf-8").splitlines()]
        order = [x for x in order if x and not x.startswith("#")]
        stray = {p.stem for p in folder.glob("*.json")} - set(order)
        if stray or len(set(order)) != len(order):
            raise StyleError(f"order.txt does not name {sorted(stray)}" if stray else "order.txt names one twice")
        for sid in order:
            with (folder / f"{sid}.json").open(encoding="utf-8") as f:
                self.add(sid, json.load(f))
        for path in sorted(looks.glob("*.json")) if looks and looks.is_dir() else []:
            with path.open(encoding="utf-8") as f:
                self.look(path.stem, json.load(f))

    def look(self, sid: str, d: dict) -> None:
        """A file of the folder feels: what single feels of a style change of its sounds and amounts, and
        feels added to one of the first styles with the patterns they need."""
        def bad(msg: str) -> None:
            raise StyleError(f"feels/{sid}.json: {msg}")

        if d.get("style") != sid or set(d) - LOOK_KEYS or "feels" not in d:
            bad(f"unknown {sorted(set(d) - LOOK_KEYS)}, or its style is not {sid}")
        if d.get("newFeels"):
            if sid in self.styles:
                bad("a feel of a style with a file of its own goes there")
            self.patterns(d, bad)
            d = {**{k: {} for k in ("newComp", "newBass", "grooves", "moves")}, **d}
            self.more_feels[sid] = d["newFeels"]
            self.moves(d, bad)
            self.files.append({**d, "id": f"{sid} (feels)", "extra": True})
        elif d.get("fills"):
            bad("fills are for the grooves of newFeels")
        for fid, x in d["feels"].items():
            fx = x.get("effects", {})
            if set(x) - {"effects", "sounds", "plain", "note"} or set(fx) - set(EFFECTS) - {"width"}:
                bad(f"{fid}: {sorted(x)}, {sorted(fx)}")
            for k, n in EFFECTS.items():
                if k in fx and (len(fx[k]) != n or any(v is not None and not 0 <= v <= 100 for v in fx[k])):
                    bad(f"{fid}: {k} needs {n} amounts, null for the style's")
            if (fx.get("tone") or [0] * 4)[3] not in (None, *range(33)) or not 0 <= fx.get("width", 0) <= 100:
                bad(f"{fid}: a sweep has 0 to 32 bars, a width 0 to 100")
            if x.get("plain") and not self.grooves.get(x["plain"], {}).get("plain"):
                bad(f"{fid}: {x['plain']} is no plain groove of a new style or of this file")
            for e, row in x.get("sounds", {}).items():
                if e not in ENGINES or len(row.split()) != 6:
                    bad(f"{fid}: sounds of {e!r}: six names, '=' for the style's, '-' for the role's own")
        self.looks.append(d)

    def feel_plain(self) -> dict[tuple[str, str], str]:
        return {(d["style"], fid): x["plain"] for d in self.looks for fid, x in d["feels"].items() if x.get("plain")}

    def look_rows(self, feels: dict[str, list[str]]) -> list[str]:
        """`feels`: the ids of every style's feels, in the order of the tables."""
        out = []
        for d in self.looks:
            sid = d["style"]
            for fid, x in d["feels"].items():
                if fid not in feels.get(sid, []):
                    raise StyleError(f"feels/{sid}.json: the style has no feel {fid}")
                fx = x.get("effects", {})
                v = lambda k: "{ " + ", ".join("255" if a is None else str(a) for a in fx.get(k, [None] * EFFECTS[k])) + " }"
                row = [f"{{ SC_BAND_STYLE_{ident(sid)}, {feels[sid].index(fid)}, {v('echo')}, {v('ensemble')}, "
                       f"{v('tone')}, {v('room')}, {fx.get('width', 255)}, "
                       f"{'SC_BAND_DRUM_' + ident(x['plain']) if x.get('plain') else 255}, {{"]
                for e, names in x.get("sounds", {}).items():
                    cells = [f"[SC_SEAT_{role}] = " + ("SC_BAND_ROLE_VOICE" if n == "-" else
                             f"SC_VOICE_KIT + SC_KIT_{n}" if role == "DRUMS" else f"SC_VOICE_{n}")
                             for role, n in zip(ROLES, names.split()) if n != "="]
                    if cells:
                        row.append(f"    [SC_ENGINE_{e.upper()}] = {{ {', '.join(cells)} }},")
                row[-1] = row[-1].rstrip(",") if len(row) > 1 else row[-1] + " { 0 }"
                out += row[:-1] + [row[-1] + " } },"]
        return out

    def add(self, sid: str, d: dict) -> None:
        def bad(msg: str) -> None:
            raise StyleError(f"{sid}.json: {msg}")

        need = KEYS - {"note", "cells", "fills", "loud", "trim"}
        if d.get("id") != sid or not re.fullmatch(r"[a-z][a-z0-9_]*", sid):
            bad(f"its id is {d.get('id')!r}; a-z 0-9 _ only")
        if set(d) - KEYS or need - set(d):
            bad(f"unknown {sorted(set(d) - KEYS)}, missing {sorted(need - set(d))}")
        if d["key"] not in NATURALS or d["richness"] not in (0, 1, 2):
            bad("key or richness")
        fx = d["effects"]
        if set(fx) - {"pump", "swell"} != set(EFFECTS) | {"width"} or any(len(fx[k]) != n for k, n in EFFECTS.items()):
            bad(f"effects need {dict(EFFECTS)} and width")
        if any(not 0 <= v <= 100 for k in EFFECTS for v in fx[k]) or not 0 <= fx["width"] <= 100 or fx["tone"][3] > 32:
            bad("an effect amount is out of range")
        self.patterns(d, bad)
        self.styles[sid] = {
            "label": d["label"], "defaultKey": d["key"], "progressions": d["progressions"],
            "leadScales": d["leadScales"], "chordDepth": d["depth"], "chordOverride": "auto", "guideTones": False,
            "feel": {"swing": "straight", "backingStyle": "pad"}, "padRole": "sustain" if d["section"] else None}
        rows = []
        for n, f in enumerate(d["feels"]):
            self.constant(d, f, bad)
            row = {k: v for k, v in f.items() if k not in ("lane", "pump", "swell")}
            if n == 0: # the generator takes a first feel from the arrangements
                ens = {"drums": "on" if f["drums"] else "off", "bass": "on", "comp": "on", "pad": "on" if d["section"] else "off"}
                lane = [{"id": "stab", "cell": f["lane"]}] if "lane" in f else []
                for t, tier in enumerate(TIERS):
                    self.recipes[f"{sid}:default:{tier}"] = {
                        "picks": {"comp": f["comp"][t], "bass": f["bass"][t]} | ({"drums": f["drums"]} if f["drums"] else {}),
                        "ensemble": ens, "extraCompLanes": lane}
                row = {k: v for k, v in row.items() if k not in ("comp", "bass")} | {"recipe": "default"}
            elif "lane" in f:
                bad("only the first feel has a lane")
            rows.append(row)
        self.feels[sid] = {"feels": rows}
        self.plain[sid] = d["plain"]
        if d["plain"] and d["plain"] not in d["grooves"]:
            bad(f"the plain groove {d['plain']} is not in grooves")
        self.moves(d, bad)
        d["_shapes"] = self.shapes(d, bad)
        self.files.append(d)

    def patterns(self, d: dict, bad) -> None:
        for name, into in (("newComp", self.comp), ("newBass", self.bass), ("cells", self.cells),
                           ("grooves", self.grooves), ("fills", self.fills)):
            for k, v in d.get(name, {}).items():
                if k in into:
                    bad(f"{name} {k} is another new style's already")
                into[k] = v
        for v in d.get("newComp", {}).values():  # turning a chord over changes every note of a picked line at once
            singles = sum(h[1] in ("low", "mid", "top", "pedal") for h in v["hits"])
            if 4 * singles >= 3 * len(v["hits"]) and "line" not in v.get("flags", []):
                v["flags"] = v.get("flags", []) + ["line"]

    @staticmethod
    def constant(d: dict, f: dict, bad) -> None:
        """A chords pattern of constant quality leaves the harmony: nobody else may say the third."""
        for comp, bass in zip(f["comp"], f["bass"]):
            if "constant" not in d["newComp"].get(comp, {}).get("flags", []):
                continue
            if d["section"]:
                bad(f"{comp} has constant quality: no section beside it, whose pad has the chords' own thirds")
            wrong = {iv for _, iv, *_ in d["newBass"].get(bass, {}).get("hits", [])} - {0, 7, 12}
            if wrong or bass not in d["newBass"]:
                bad(f"{comp} has constant quality: beside it a new bass figure of 0, 7 and 12 only, not {bass}")

    @staticmethod
    def shapes(d: dict, bad) -> list[str]:
        """Rows of sc_amounts.c: the feels that have a pump or a swell of their own, then the style's."""
        out, usual = [], {k: d["effects"].get(k) for k in ("pump", "swell")}
        whole = lambda v, lo, hi: isinstance(v, int) and lo <= v <= hi
        for n, f in [*enumerate(d["feels"]), ("SC_BAND_NONE", usual)]:
            if not (f.get("pump") or f.get("swell") or "pump" in f and usual["pump"] or "swell" in f and usual["swell"]):
                continue
            pump, swell = (f.get(k, usual[k]) or {} for k in ("pump", "swell"))
            amounts = [pump.get(k, 0) for k in PUMPED]
            release, kicks = pump.get("release", 75), pump.get("kicks", "groove")
            if set(pump) - set(PUMPED) - {"release", "kicks"} or not all(whole(v, 0, 100) for v in amounts) or \
                    not whole(release, 10, 200) or kicks not in ("groove", "four"):
                bad(f"the pump {pump} is not understood")
            if set(swell) - {"chords", "section"}:
                bad(f"a swell is for chords and section, not {sorted(swell)}")
            two = []
            for who in ("chords", "section"):
                if who not in swell:
                    two.append("{ 0 }")
                    continue
                w = {"from": 100, "to": 100, "over": "chord", "turn": 0, "curve": "even", **swell[who]}
                beats = {"chord": 0, "loop": 255}.get(w["over"], w["over"]) if w["over"] != 0 else None
                if len(w) != 5 or not all(whole(w[k], 0, 100) for k in ("from", "to")) or w["from"] == w["to"] or \
                        not whole(beats, 0, 255) or not whole(w["turn"], 0, 99) or w["curve"] not in CURVES:
                    bad(f"the swell {swell[who]} is not understood")
                two.append(f"{{ {100 - w['from']}, {100 - w['to']}, {beats}, {w['turn']}, {CURVES.index(w['curve'])} }}")
            out.append(f"{{ SC_BAND_STYLE_{ident(d['id'])}, {n}, {{ {', '.join(map(str, amounts))} }}, {release}, "
                       f"{int(kicks == 'four')}, {{ {', '.join(two)} }} }},")
        return out

    def moves(self, d: dict, bad) -> None:
        """Turns the moves into rows of the C tables, checked."""
        rows = d["_moves"] = {"comp": [], "bass": [], "drums": []}
        new = {"comp": d["newComp"], "bass": d["newBass"], "drums": d["grooves"]}
        for kind in d["moves"]:
            if kind not in new or set(d["moves"][kind]) - set(new[kind]):
                bad(f"moves for something that is not new here: {kind}")
        for kind, patterns in new.items():
            for pid, p in patterns.items():
                moves = d["moves"].get(kind, {}).get(pid, [])
                if kind == "bass" and is_drone(p) and not moves:
                    continue
                if p.get("plain"):
                    if moves:
                        bad(f"{pid}: a plain groove is the same in every take")
                    continue
                n = {w: sum(m[0] == w for m in moves) for w in ("any", "end")}
                if n["any"] + n["end"] != len(moves) or n["any"] < ANY_MIN or n["end"] < END_MIN or max(n.values()) > MOVES_MAX:
                    bad(f"{pid}: moves need {ANY_MIN} to {MOVES_MAX} 'any' and {END_MIN} to {MOVES_MAX} 'end'; found {n}")
                per_bar = 16 if kind == "bass" else int(p["div"]) * 4
                enum = {"comp": "COMP", "bass": "BASS", "drums": "DRUM"}[kind]
                for m in moves:
                    if kind == "drums" and p.get("timeline") == "clave" and any(e[0] == "clave" for e in m[1:]):
                        bad(f"{pid}: a clave that is the timeline is never changed: {m}")
                    edits = [x for e in m[1:] for x in self.edit(kind, pid, e, per_bar, bad)]
                    if not 1 <= len(edits) <= 3:
                        bad(f"{pid}: {len(edits)} edits in {m}; an open hat counts as two, three are allowed")
                    rows[kind].append(f"{{ SC_BAND_{enum}_{ident(pid)}, {m[0].upper()}, {len(edits)}, "
                                      f"{{ {', '.join(edits)} }} }},")

    @staticmethod
    def edit(kind: str, pid: str, e: list, per_bar: int, bad) -> list[str]:
        def at(step) -> int:
            if not isinstance(step, int) or not (2 if kind == "bass" else 1) <= step <= per_bar:
                bad(f"{pid}: step {step} in {e}")
            return step - 1

        gone = e[-1] == "-"
        try:
            if kind == "comp":
                byte = 0 if gone else TARGET[e[1]] | ARTIC[e[2]] << 4 | (0x80 if e[3] else 0)
                return [f"{{ {at(e[0])}, 0x{byte:02X}, 0 }}"]
            if kind == "bass":
                if gone:
                    return [f"{{ {at(e[0])}, GONE, 0 }}"]
                if e[1] != "approach" and not 0 <= e[1] <= 12:
                    bad(f"{pid}: {e[1]} semitones")
                return [f"{{ {at(e[0])}, {'APPR' if e[1] == 'approach' else e[1]}, {'gna'.index(e[2])} }}"]
            where = at(e[1]) * (48 // per_bar)
            if len(e) == 2 and e[0] == "open":
                return [f"{{ {where}, 0, SC_BAND_DV_HH_CLOSED }}", f"{{ {where}, SC_BAND_HIT_NORMAL, SC_BAND_DV_HH_OPEN }}"]
            hit = "0" if gone else "SC_BAND_HIT_" + HIT[e[2]]
            if len(e) == 4 and not gone:
                hit += f" | {roll_code(pid, e[3][0], e[3][1:] or '.', per_bar // 4)} << 3"
                if e[3][0] in "ts" and e[1] == per_bar:
                    bad(f"{pid}: the roll in {e} passes the bar line")
            return [f"{{ {where}, {hit}, SC_BAND_DV_{VOICE[e[0]]} }}"]
        except FeelError as err:
            bad(str(err))
        except (KeyError, IndexError, TypeError, ValueError):
            bad(f"{pid}: the edit {e} is not understood")

    # ---- what the hand-written tables append ------------------------------------------------

    def loud(self, kind: str) -> str:
        out = [str(SHARED_LOUD[k]) for k in SHARED_COMP] if kind == "comp" and "arp_chord" in self.comp else []
        for d in self.files:
            known = d.get("loud", {}).get(kind, {})
            for k in d["newComp" if kind == "comp" else "newBass"]:
                if k not in known:
                    self.notes.append(f"{d['id']}: {kind} {k} has no measured loudness yet (sc_loudness)")
                louder = d.get("trim", {}).get(kind, {}).get(k, 1.0)
                out.append(str(round(known.get(k, LOUD_UNKNOWN) / louder)))
        if kind == "bass":
            out += [str(int(self.samples["loud"]["bass"].get(k, LOUD_UNKNOWN))) for k in self.samples["newBass"]]
        return ", ".join(out)

    def header(self) -> str:
        def rows(value) -> str:
            return " ".join(f"[SC_BAND_STYLE_{ident(d['id'])}] = {value(d)}," for d in self.files if not d.get("extra"))

        braces = lambda v: "{ " + ", ".join(map(str, v)) + " }"
        macros = [("COMP_LOUD", self.loud("comp"), "after the measured loudness of the comps, in their order"),
                  ("BASS_LOUD", self.loud("bass"), "the same for the bass figures"),
                  ("RICHNESS", rows(lambda d: d["richness"]), "0 to 2"),
                  ("ECHO", rows(lambda d: braces(d["effects"]["echo"])), "chords, section, arp, lead"),
                  ("ENSEMBLE", rows(lambda d: braces(d["effects"]["ensemble"])), "section, chords"),
                  ("TONE", rows(lambda d: braces(d["effects"]["tone"])), "chords, section, arp, bars of a sweep"),
                  ("ROOM", rows(lambda d: braces(d["effects"]["room"])), "chords, section, arp, lead, drums"),
                  ("WIDTH", rows(lambda d: d["effects"]["width"]), "0 to 100")]
        for kind, name in (("comp", "COMP"), ("bass", "BASS"), ("drums", "DRUM")):
            macros.append((f"{name}_MOVES", [r for d in self.files for r in d["_moves"][kind]],
                           f"what another take may change, {kind}: rows of band_takes.c"))
        macros.append(("FEEL_LOOKS", self.look_rows(self.feel_ids), "what single feels change: rows of band_looks.c"))
        macros.append(("SHAPE", [r for d in self.files for r in d.get("_shapes", [])], "pump and swell: rows of sc_amounts.c"))
        out = ["/* GENERATED by tools/bandgen/gen_band_tables.py. Do not edit by hand. */\n"
               "/* What the styles after the first ones add to the tables that are written by hand: fullness,\n"
               " * effect amounts, width, measured loudness and the moves of the takes. Each macro ends such a table. */\n"
               "#ifndef SC_BAND_NEW_STYLES_H\n#define SC_BAND_NEW_STYLES_H\n\n#include \"band_tables.h\"\n"]
        for name, body, what in macros:
            if isinstance(body, list):
                out.append(f"\n/* {what} */\n#define SC_NEW_STYLES_{name}" + "".join(f" \\\n    {r}" for r in body) + "\n")
                continue
            words, lines, cur = body.split(" "), [], "   "
            for w in words:
                if len(cur) + len(w) > 94:
                    lines.append(cur)
                    cur = "   "
                cur += " " + w
            lines.append(cur)
            text = " \\\n".join(lines).rstrip()
            out.append(f"\n/* {what} */\n#define SC_NEW_STYLES_{name}" + (f" \\\n{text}\n" if body else "\n"))
        return "".join(out) + "\n#endif\n"
