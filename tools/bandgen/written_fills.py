"""Fills a style writes for its own grooves: read, checked and laid out for gen_band_tables.py.

A pool "fills" beside "grooves" (in a style's file, a file of the folder feels, or feels.json), and in a groove
"fills": [id, ...] in order of preference. A fill of the pool:

    beats    1, 2 or 4
    energy   "low" (few notes, or a hole) | "high", which is the default
    use      letters: a by himself, t at the end of a phrase (1 beat only), p on demand.
             Default: 1 beat "tp", 2 and 4 beats "ap"
    land     "groove", the default, or "crash" at the next downbeat (only when played by himself)
    keeps    limbs of the groove that play on: kick, hand, time, pedal
    lanes    as in a groove, over the beats of the fill: kick, hand, time, hh_pedal, clap with lane, div,
             pat, roll, ramp, vel, base. None at all: silence. Hand percussion always plays on

A groove with fills has fillEvery and turnBeats (0 or 1) per density: how often he fills by himself, and whether
a phrase ends on a turn. "generalEvery" says how often a groove of one bar has a general fill in a song from
before there were these; without it that is read off fillEvery as ever.

Standard library only."""
from __future__ import annotations

from drum_feels import HATS, SLOTS, TIERS, Lane, Report, check_hits, split_lane

KEYS = {"beats", "energy", "use", "land", "keeps", "lanes", "note"}
LANE_KEYS = {"lane", "div", "pat", "roll", "ramp", "vel", "base"}
LANES = ("kick", "hand", "time", "hh_pedal", "clap")
USES = {"a": 1, "t": 2, "p": 4}
STYLE_MOST, GROOVE_MOST, ALL_MOST = 8, 6, 254
BEAT_HITS, FILL_HITS = 16, 40  # what the limbs that play on strike counts too
BEAT = SLOTS // 4
TOMS = ("tom_hi", "tom_mid", "tom_low", "tom_floor")
KEPT = {"kick": ("kick",), "hand": ("snare", "snare_xstick", "clap", *TOMS),
        "time": (*HATS, "ride", "tom_floor"), "pedal": ("hh_pedal",)}
LIMB = {"clap": "hand", "hh_pedal": "pedal"}
ROLLED = ("kick", "snare", "snare_xstick", "clap", "hh_closed", *TOMS)
HITS_OF, STEPS_OF = (1, 2, 3, 4, 6, 3, 6, 2), (1, 1, 1, 1, 1, 2, 2, 1)  # by the kind of a roll
LOUDNESS = (0, 3, 2, 1, 1)  # of a hit, to compare


class Fill:
    def __init__(self, fid: str, d: dict, rep: Report) -> None:
        self.id, self.where, before = fid, f"fill {fid}", len(rep.errors)
        self.beats = d.get("beats")
        self.lanes: list[Lane] = []
        self.ok = False
        if set(d) - KEYS:
            rep.error(self.where, f"unknown fields {sorted(set(d) - KEYS)}")
        if self.beats not in (1, 2, 4):
            rep.error(self.where, f"{self.beats!r} beats: 1, 2 or 4")
            return
        self.low = d.get("energy", "high") == "low"
        if d.get("energy", "high") not in ("low", "high"):
            rep.error(self.where, f"energy {d['energy']!r}: low or high")
        self.use = d.get("use", "tp" if self.beats == 1 else "ap")
        if not self.use or set(self.use) - set(USES) or len(set(self.use)) != len(self.use):
            rep.error(self.where, f"use {self.use!r}: letters of a, t and p")
        elif "t" in self.use and self.beats != 1:
            rep.error(self.where, "the end of a phrase is 1 beat")
        self.crash = d.get("land", "groove") == "crash"
        if d.get("land", "groove") not in ("groove", "crash"):
            rep.error(self.where, f"land {d['land']!r}: groove or crash")
        elif self.crash and "a" not in self.use:
            rep.error(self.where, "only a fill he plays by himself says that it lands on a crash")
        self.keeps = list(d.get("keeps", []))
        if set(self.keeps) - set(KEPT) or len(set(self.keeps)) != len(self.keeps):
            rep.error(self.where, f"keeps {self.keeps}: of {', '.join(KEPT)}")
            self.keeps = []
        self.slots = self.beats * BEAT
        for n, ln in enumerate(d.get("lanes", []), 1):
            w = f"{self.where} lane {n}"
            if set(ln) - LANE_KEYS or {"lane", "div", "pat"} - set(ln):
                rep.error(w, f"has {sorted(ln)}; needs lane, div and pat, may have roll, ramp, vel and base")
            elif ln["lane"] not in LANES:
                rep.error(w, f"{ln['lane']!r} is not one of {', '.join(LANES)}")
            elif ln["div"] not in (3, 4):
                rep.error(w, f"div {ln['div']!r}: 4, or 3 for triplets")
            else:
                if LIMB.get(ln["lane"], ln["lane"]) in self.keeps:
                    rep.error(w, f"the {LIMB.get(ln['lane'], ln['lane'])} plays on and has a lane")
                self.lanes += split_lane(self.where, ln, 1, n, rep, self.beats)
        for L in self.lanes:
            for i, r in enumerate(L.roll):
                if r and L.voice not in ROLLED:
                    rep.error(self.where, f"no roll on {L.voice} (step {i + 1})")
                if r and i + STEPS_OF[r & 7] > L.steps:
                    rep.error(self.where, f"the roll at step {i + 1} of {L.voice} is longer than the fill")
        self.ok = len(rep.errors) == before
        if self.ok:
            self.check_alone(rep)

    def events(self) -> dict[int, list]:
        """slot of the fill -> [(limb, voice, hit, strokes)]."""
        out: dict[int, list] = {}
        for L in self.lanes:
            for i, h in enumerate(L.hit):
                if h:
                    out.setdefault(i * 12 // L.div, []).append((L.limb, L.voice, h, HITS_OF[L.roll[i] & 7]))
        return out

    def check_alone(self, rep: Report) -> None:
        ev = self.events()
        for L in self.lanes:
            for i, r in enumerate(L.roll):
                at, last = i * 12 // L.div, (i + STEPS_OF[r & 7]) * 12 // L.div
                if r and any(e[0] == L.limb for s in range(at + 1, last) for e in ev.get(s, [])):
                    rep.error(self.where, f"the {L.limb} has a hit inside its roll at step {i + 1} of {L.voice}")
        if self.low or not ev:
            return
        loud = {s: max(LOUDNESS[e[2]] for e in es) for s, es in ev.items()}
        if max(s for s, x in loud.items() if x == max(loud.values())) < self.slots // 2:
            rep.note(self.where, "its loudest hits are not in its last half")
        if len(set(loud.values())) == 1 and not any(r >> 3 for L in self.lanes for r in L.roll):
            rep.note(self.where, "every hit has one strength")

    def mask(self, voices: list[str]) -> int:
        return sum(1 << voices.index(v) for v in {v for limb in self.keeps for v in KEPT[limb]})


class Fills:
    """`defs`: the fills in the order of the tables; `by_groove`: groove id -> their numbers."""

    def __init__(self) -> None:
        self.defs: list[Fill] = []
        self.by_groove: dict[str, list[int]] = {}


def with_fill(g, tier: int, f: Fill, bar: int, end_beat: int) -> tuple[dict, dict, int]:
    """The groove twice round, with the fill ending on `end_beat` of `bar`: every hit, those of the
    window that play on, and the first slot of the fill."""
    total, start = g.bars * SLOTS, bar * SLOTS + end_beat * BEAT - f.slots
    ev = {s + k * total: [e[:3] for e in es] for k in (0, 1) for s, es in g.slots(tier).items()}
    kept = {}
    for s in range(start, start + f.slots):
        stay = [e for e in ev.pop(s, []) if e[0] == "perc" or any(e[1] in KEPT[k] for k in f.keeps)]
        if stay:
            ev[s], kept[s - start] = list(stay), stay
    for s, es in f.events().items():
        ev.setdefault(start + s, []).extend(e[:3] for e in es)
    return ev, kept, start


def check_in(g, f: Fill, rep: Report) -> None:
    """The fill in a groove that names it, in every density and at every place it can come."""
    said: set[str] = set()

    def once(say, msg: str) -> None:
        if msg not in said:
            said.add(msg)
            say(f"{f.where} in {g.id}", msg)

    total = 2 * g.bars * SLOTS
    row = getattr(g, "row", 2)
    if len({"hand", "time"} & set(f.keeps)) == 1:
        other = "time" if "hand" in f.keeps else "hand"
        if any(L.voice == "tom_floor" and L.limb == other for L in g.lanes):
            once(rep.error, f"keeps one of the two hands, and the floor tom is the other's ({other})")
    for t, tier in enumerate(TIERS):
        have = g.slots(t)
        own = set(check_hits({s + k * total // 2: es for k in (0, 1) for s, es in have.items()}, total,
                             double=g.double, row=row))
        ends = range(1, 5) if f.beats == 1 and "p" in f.use else (4,)
        for bar in range(g.bars):
            for end in ends:
                ev, kept, start = with_fill(g, t, f, bar, end)
                for b in check_hits(ev, total, double=g.double, row=row):
                    if b not in own:
                        once(rep.error, f"{tier}: {b}")
                count = [0] * f.beats
                for s, es in f.events().items():
                    count[s // BEAT] += sum(e[3] for e in es)
                for L in g.lanes: # rolls of what plays on
                    for i in range(L.steps):
                        s = i * 12 // L.div - start
                        if L.plays(t, i) and any(e[1] == L.voice for e in kept.get(s, [])) and L.limb != "perc":
                            count[s // BEAT] += HITS_OF[L.roll[i] & 7]
                if max(count) > BEAT_HITS or sum(count) > FILL_HITS:
                    once(rep.error, f"{tier}: {count} hits in its beats, with what plays on: "
                                    f"{BEAT_HITS} a beat and {FILL_HITS} in all")
                gone = [False] * f.beats
                for s in range(f.slots):
                    gone[s // BEAT] |= len(kept.get(s, [])) < len(have.get(start + s, []))
                hit = [any(s // BEAT == b for s in f.events()) for b in range(f.beats)]
                quiet = [b + 1 for b in range(f.beats) if not gone[b] and not hit[b]]
                if "p" in f.use and end == 4 and (len(quiet) == f.beats or (quiet and not f.low)):
                    once(rep.error, f"{tier}: nothing is heard to change in beat {quiet}: the button would seem dead")
                if not f.lanes and any(e[0] == "perc" for es in kept.values() for e in es):
                    once(rep.note, f"{tier}: hand percussion goes on through the silence")
                for L in g.lanes:
                    for i in range(L.steps):
                        s = i * 12 // L.div
                        if L.plays(t, i) and L.roll[i] and L.limb != "perc" and \
                                s < start < (i + STEPS_OF[L.roll[i] & 7]) * 12 // L.div:
                            once(rep.note, f"{tier}: a roll of the groove runs into it")


def build(stage2, pool: dict, rep: Report) -> Fills:
    """`stage2`: what drum_feels.load() made, with the users of every groove."""
    out = Fills()
    made = {k: Fill(k, v, rep) for k, v in pool.items() if k != "note"}
    names = {g.id: g.fills for g in stage2.grooves.values() if g.fills}
    used = {f for ids in names.values() for f in ids}
    for k in made:
        if k not in used:
            rep.error(f"fill {k}", "no groove names it")
    if len(made) > ALL_MOST:
        rep.error("fills", f"{len(made)}, there is room for {ALL_MOST}")
    styles: dict[str, set] = {}
    for gid, ids in names.items():
        g, users = stage2.grooves[gid], stage2.users.get(gid, {})
        who = sorted({st for st, _ in users})
        for st in who:
            styles.setdefault(st, set()).update(ids)
        if len(who) > 1:
            rep.error(gid, f"has fills and is played by {', '.join(who)}: give the style a groove of its own")
        if len(ids) > GROOVE_MOST or len(set(ids)) != len(ids):
            rep.error(gid, f"{len(ids)} fills, or one twice; {GROOVE_MOST} at most")
        if missing := [k for k in ids if k not in made]:
            rep.error(gid, f"unknown fills {missing}")
            continue
        fills = [made[k] for k in ids]
        if not all(f.ok for f in fills):
            continue
        out.by_groove[gid] = [list(made).index(k) for k in ids]
        if any("p" in f.use for f in fills) and not any("p" in f.use and f.beats == 4 for f in fills):
            rep.error(gid, "has fills for the button but none of 4 beats, for an early press")
        if not any("p" in f.use for f in fills):
            rep.note(gid, "no fill for the button: it plays the general ones")
        swings = {f["swing"] for _, f in users if f}
        for f in fills:
            for L in f.lanes:
                if L.div == 3 and g.div == 4 and swings - {50}:
                    rep.error(gid, f"{f.id} has triplets, and the groove swings")
                if L.div == 4 and g.div == 3:
                    rep.error(gid, f"{f.id} has 16ths in a groove of triplets")
            check_in(g, f, rep)
        if g.plain:
            continue # never by himself: expand() lets him have no fillEvery and no turnBeats
        autos, turns = ([f for f in fills if u in f.use] for u in "at")
        for t, tier in enumerate(TIERS):
            if g.fill_every[t] and not autos:
                rep.error(gid, f"{tier}: fillEvery {g.fill_every[t]} and no fill with use a")
            if g.bars == 2 and g.fill_every[t] % 2:
                rep.error(gid, f"{tier}: fillEvery {g.fill_every[t]} in a groove of two bars")
            if g.turn_beats[t] > 1 or (g.turn_beats[t] and not turns):
                rep.error(gid, f"{tier}: turnBeats {g.turn_beats[t]}: 0, or 1 with a fill that has use t")
        if autos and not any(g.fill_every):
            rep.note(gid, "fills with use a, but fillEvery is 0")
        if len(autos) == 1 and any(g.fill_every):
            rep.note(gid, "one automatic fill: another take has none to change to")
    for st, ids in styles.items():
        if len(ids) > STYLE_MOST:
            rep.error(st, f"{len(ids)} fills, a style has at most {STYLE_MOST}")
    out.defs = list(made.values())
    return out


def tables(fills: Fills, grooves: list[str], voices: list[str], wrap) -> tuple[list[str], dict[str, int], int]:
    """The C lines, the counts for the header and the bytes."""
    steps, lanes, defs, ids, per = [], [], [], [], []
    for f in fills.defs:
        defs.append(f"    {{ {len(lanes)}, {f.mask(voices)}, {len(f.lanes)}, {f.beats}, "
                    f"{sum(USES[u] for u in f.use)}, {int(f.low)}, {int(f.crash)} }}, /* {f.id} */")
        for L in f.lanes:
            lanes.append(f"{{ {len(steps)}, {voices.index(L.voice)}, {L.div}, {L.steps}, {L.vel} }}")
            steps += [str(h | r << 3) for h, r in zip(L.hit, L.roll)]
    for k in grooves:
        mine = fills.by_groove.get(k, [])
        per.append(f"{{ {len(ids) if mine else 0}, {len(mine)} }}")
        ids += map(str, mine)
    counts = {"SC_BAND_FILL_DEF_COUNT": len(defs), "SC_BAND_FILL_LANE_COUNT": len(lanes),
              "SC_BAND_FILL_POOL": len(steps), "SC_BAND_FILL_ID_COUNT": len(ids)}
    size = 10 * len(defs) + 6 * len(lanes) + len(steps) + len(ids) + 4 * len(per)
    C = ["/* Fills written for a groove. */",
         "const uint8_t sc_band_fill_steps[SC_BAND_FILL_POOL + 1] = {", *wrap([*steps, "0"]), "};",
         "const sc_band_drum_lane sc_band_fill_lanes[SC_BAND_FILL_LANE_COUNT + 1] = {",
         *wrap([*lanes, "{ 0, 0, 4, 0, 0 }"]), "};",
         "const sc_band_fill_def sc_band_fill_defs[SC_BAND_FILL_DEF_COUNT + 1] = {", *defs, "    { 0 }", "};",
         "const uint8_t sc_band_fill_ids[SC_BAND_FILL_ID_COUNT + 1] = {", *wrap([*ids, "0"]), "};",
         "const sc_band_groove_fill_list sc_band_groove_fills[SC_BAND_DRUM_COUNT] = {", *wrap(per), "};"]
    return C, counts, size
