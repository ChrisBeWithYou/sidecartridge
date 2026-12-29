"""The drummer's second stage for gen_band_tables.py: reads feels.json and fills.json, expands
the limb cells into one-voice lanes, checks what a drummer with two hands and two feet can play,
and prints a report per groove and density tier.

Lane characters: `.` rest, `n a g` normal, accent, ghost, `x` feathered. A `hand` lane also has
`s S q` (cross-stick) and `h m l f`, `H M L F` (toms); a `time` lane has `o` (open hat) and
`f F` (floor tom), and its base voice is the closed hat or the ride. A `clap` lane (`n a g`) is the
drummer's own hand. `shaker`, `tambourine`, `cowbell`, `clave` (`n a g`) and `congas` (`h l s g`,
`H L`, `S`: open high, open low, slap, ghost slap, accents) belong to a second player, who has no limb of the
drummer's and goes on through his fills. `from` holds one digit per
hit: the first tier it plays in. `lock` holds the kick's tie to the bass: A anchor, f fixed,
m may move, p optional on an empty step. `roll` splits a hit into even ones over its own step: 2, 3, 4
or 6 of them, or over two steps: t for three, s for six. `ramp` makes them louder (u) or softer (d).
`f` is a flam: a soft stroke just before the hit, which stays where it is; it has no ramp.

Drum step byte: bits 0-2 hit, 3-4 from, 5-7 lock. Standard library only."""

from __future__ import annotations

import json
from pathlib import Path

HITS = ".angx"
TIERS = ["sparse", "groove", "full"]
LOCKS = " Afmp"
ROLLS = {"2": (1, 2, 1), "3": (2, 3, 1), "4": (3, 4, 1), "6": (4, 6, 1), "t": (5, 3, 2), "s": (6, 6, 2),
         "f": (7, 2, 1)}
                       # code, hits, steps: sc_band_roll in band_tables.h
RAMPS = ".ud"
PPQ = 960
HAND = {"n": ("snare", 2), "a": ("snare", 1), "g": ("snare", 3),
        "s": ("snare_xstick", 2), "S": ("snare_xstick", 1), "q": ("snare_xstick", 3),
        "h": ("tom_hi", 2), "m": ("tom_mid", 2), "l": ("tom_low", 2), "f": ("tom_floor", 2),
        "H": ("tom_hi", 1), "M": ("tom_mid", 1), "L": ("tom_low", 1), "F": ("tom_floor", 1)}
CONGAS = {"h": ("conga_hi", 2), "H": ("conga_hi", 1), "l": ("conga_low", 2), "L": ("conga_low", 1),
          "s": ("conga_slap", 2), "S": ("conga_slap", 1), "g": ("conga_slap", 3)}
PERC = ("shaker", "tambourine", "cowbell", "clave", "conga_hi", "conga_low", "conga_slap")
PERC_MOST = 3          # strokes of the second player on one step, and instruments in a tier
STROKES_MOST = 7       # of everybody on one step: the engine takes 8, a fill's crash is one
HATS = ("hh_closed", "hh_open")
LIMBS = {"kick": "kick", "snare": "hand", "snare_xstick": "hand", "tom_hi": "hand",
         "tom_mid": "hand", "tom_low": "hand", "tom_floor": "hand", "hh_closed": "time",
         "hh_open": "time", "ride": "time", "hh_pedal": "pedal", "crash": "crash",
         "clap": "clap", **{v: "perc" for v in PERC}}
# Today's fill families, until the banks have fills of their own.
FAMILY = {"rock": "rock_tom", "metal": "rock_tom", "dance": "rock_tom", "country": "rock_tom",
          "funk": "funk_snare", "street": "funk_snare", "afro": "funk_snare",
          "jazz": "jazz_tom", "shuffle": "jazz_tom", "punk": "rock_tom", "light": None, "latin": None,
          "reggae": None, "box": None}
PEDALS = ("tonic", "fifth")
SECOND_PCT, DRAG_MAX = (20, 100), 60
SPEED_ONE_HAND = 110   # BPM: all 16ths with one hand
SPEED_ONE_FOOT = 150   # BPM: two kicks on neighbouring 16ths
GHOSTS_A_BAR = 5
SLOTS = 48             # a bar in 80-tick slots
NAME_MAX = 12
SLIDE_PREV = 127       # SC_BAND_SLIDE_PREV
ARP_RATES = (0, 25, 30, 50, 60)  # notes a second; 0: a frame of the engine's own chip
LEN_MAX = 255          # tenths of a step: sc_band_bass_lens is one byte a note
MOVES_MIN, TURNS_MIN = 10, 3


class FeelError(Exception):
    pass


def fail(msg: str) -> None:
    raise FeelError(msg)


def clean(s: str) -> str:
    return s.replace(" ", "").replace("|", "")


def roll_code(where: str, roll: str, ramp: str, div: int) -> int:
    """The roll byte of a hit: bits 0-2 the kind, 3-4 the ramp."""
    if roll not in ROLLS or ramp not in RAMPS:
        fail(f"{where}: roll {roll!r} with ramp {ramp!r}")
    if roll == "f" and ramp != ".":
        fail(f"{where}: a flam has no ramp")
    code, hits, steps = ROLLS[roll]
    if PPQ // div * steps % hits:
        fail(f"{where}: {hits} hits do not divide {steps} step(s) of a grid of {div} a beat")
    return code | RAMPS.index(ramp) << 3


class Report:
    def __init__(self) -> None:
        self.errors: list[str] = []
        self.notes: list[str] = []
        self.lines: list[str] = []

    def error(self, where: str, msg: str) -> None:
        self.errors.append(f"{where}: {msg}")

    def note(self, where: str, msg: str) -> None:
        self.notes.append(f"{where}: {msg}")


class Lane:
    """One voice of one limb. `src` numbers the written lane it came from."""

    def __init__(self, limb, voice, div, steps, vel, tiers, src, alt=False):
        self.limb, self.voice, self.div, self.steps = limb, voice, div, steps
        self.vel, self.tiers, self.src, self.alt = vel, tiers, src, alt
        self.hit = [0] * steps
        self.frm = [0] * steps
        self.lock = [0] * steps
        self.roll = [0] * steps

    def bytes(self) -> list[int]:
        return [h | (f << 3) | (k << 5) for h, f, k in zip(self.hit, self.frm, self.lock)]

    def plays(self, tier: int, step: int) -> bool:
        return bool(self.tiers >> tier & 1) and self.hit[step] != 0 and self.frm[step] <= tier


def tier_mask(s) -> int:
    if s is None:
        return 7
    m = 0
    for ch in str(s):
        if ch not in "012":
            fail(f"tiers {s!r}")
        m |= 1 << int(ch)
    return m


def split_lane(gid: str, ln: dict, bars: int, src: int, rep: Report, beats: int = 0) -> list[Lane]:
    """A written lane as one-voice lanes over the whole groove, or over the beats of a fill."""
    where = f"{gid} lane {src} ({ln['lane']})"
    kind, div, pat = ln["lane"], int(ln["div"]), clean(ln["pat"])
    one, steps = div * 4, div * 4 * bars
    if beats:
        one = steps = div * beats
    n = len(pat)
    if n not in (one, steps):
        rep.error(where, f"pat has {n} steps, " + (f"the fill {steps}" if beats else f"a bar is {one} and the groove {steps}"))
        return []
    frm, lock = ln.get("from"), ln.get("lock")
    frm = clean(frm) if frm is not None else None
    lock = clean(lock) if lock is not None else None
    roll, ramp = (clean(ln[k]) if k in ln else None for k in ("roll", "ramp"))
    for name, s in (("from", frm), ("lock", lock), ("roll", roll), ("ramp", ramp)):
        if s is not None and len(s) != n:
            rep.error(where, f"{name} has {len(s)} steps, pat {n}")
            return []
    if lock and kind != "kick":
        rep.error(where, "only a kick lane has a lock")
    base = ln.get("base", "hh_closed")
    vel, mask = round(float(ln.get("vel", 1.0)) * 100), tier_mask(ln.get("tiers"))
    out: dict[str, Lane] = {}
    for i in range(steps):
        k = i % n
        ch = pat[k]
        d = frm[k] if frm else ("0" if ch != "." else ".")
        lk = lock[k] if lock else "."
        if (d in "012") != (ch != "."):
            rep.error(where, f"from {d!r} on {ch!r} at step {k + 1}")
        if lk != "." and lk not in LOCKS[1:]:
            rep.error(where, f"lock {lk!r} at step {k + 1}")
            continue
        if lk == "p" and ch != ".":
            rep.error(where, f"lock p on a hit at step {k + 1}")
        if lk in "Afm" and ch == ".":
            rep.error(where, f"lock {lk} on a rest at step {k + 1}")
        rl, up = roll[k] if roll else ".", ramp[k] if ramp else "."
        if (rl != "." and ch == ".") or (up != "." and rl == "."):
            rep.error(where, f"a roll without a hit or a ramp without a roll at step {k + 1}")
            continue
        if ch == "." and lk == ".":
            continue
        if ch == ".":
            voice, hit = "kick", 0
        elif kind == "hand":
            if ch not in HAND:
                rep.error(where, f"unknown hand hit {ch!r} at step {k + 1}")
                continue
            voice, hit = HAND[ch]
        elif kind == "congas":
            if ch not in CONGAS:
                rep.error(where, f"unknown conga stroke {ch!r} at step {k + 1}")
                continue
            voice, hit = CONGAS[ch]
        elif kind == "time" and ch in "of F":
            voice, hit = {"o": ("hh_open", 2), "f": ("tom_floor", 2), "F": ("tom_floor", 1)}[ch]
        else:
            voice = base if kind == "time" else kind
            if ch not in HITS or (ch == "x" and (kind in ("time", "clap") or kind in PERC)) or voice not in LIMBS or kind.startswith("conga_"):
                rep.error(where, f"unknown hit {ch!r} at step {k + 1}")
                continue
            hit = HITS.index(ch)
        if voice not in out:
            limb = "time" if kind == "time" else LIMBS[voice]
            out[voice] = Lane(limb, voice, div, steps, vel, mask, src, bool(ln.get("alt")))
        out[voice].hit[i] = hit
        out[voice].frm[i] = int(d) if d in "012" and ch != "." else 0
        out[voice].lock[i] = LOCKS.index(lk) if lk != "." else 0
        out[voice].roll[i] = roll_code(where, rl, up, div) if rl != "." else 0
        if lk == "." and kind == "kick" and lock is None and ch != ".":
            out[voice].lock[i] = LOCKS.index("f")
        elif lk == "." and kind == "kick" and ch != ".":
            rep.error(where, f"a hit without a lock at step {k + 1}")
    return list(out.values())


class Groove:
    def __init__(self, gid: str, g: dict, lanes: list[Lane], new: bool):
        self.id, self.new = gid, new
        self.div, self.bars = int(g["div"]), int(g.get("bars", 1))
        self.pre_swung = bool(g.get("preSwung"))
        self.lanes = lanes
        self.fill_every = list(g.get("fillEvery", [0, 0, 0]))
        self.turn_beats = list(g.get("turnBeats", [0, 0, 0]))
        self.bank, self.moves = g.get("fillBank"), g.get("moves")
        self.flow, self.timeline = bool(g.get("flow")), g.get("timeline")
        self.compound, self.brush = bool(g.get("compound")), bool(g.get("brush"))
        self.double, self.marked = bool(g.get("doublePedal")), new
        self.overlays_from = int(g.get("overlaysFrom", 0))
        self.family = g.get("fillFamily")
        self.plain = bool(g.get("plain"))
        self.fills = list(g.get("fills", []))  # ids of written_fills.py
        self.general_every = g.get("generalEvery")

    def slots(self, tier: int, lanes=None):
        """slot -> [(limb, voice, hit, lane)] over the groove."""
        out: dict[int, list] = {}
        for ln in self.lanes if lanes is None else lanes:
            for i in range(ln.steps):
                if ln.plays(tier, i):
                    out.setdefault(i * 12 // ln.div, []).append((ln.limb, ln.voice, ln.hit[i], ln))
        return out


def expand(gid: str, g: dict, cells: dict, rep: Report) -> Groove:
    lanes, bars = [], int(g["bars"])
    for n, raw in enumerate(g["lanes"], 1):
        ln = dict(raw)
        if "cell" in ln:
            if ln["cell"] not in cells:
                rep.error(gid, f"unknown cell {ln['cell']!r}")
                continue
            ln = {**cells[ln["cell"]], **{k: v for k, v in ln.items() if k != "cell"}}
        lanes += split_lane(gid, ln, bars, n, rep)
    unknown = set(g) - {"div", "bars", "preSwung", "compound", "flow", "timeline", "brush",
                        "doublePedal", "fillBank", "fillEvery", "turnBeats", "moves", "lanes", "plain", "bpm",
                        "fills", "generalEvery"}
    if unknown:
        rep.error(gid, f"unknown fields {sorted(unknown)}")
    out = Groove(gid, g, lanes, True)
    if (out.div == 3) != out.pre_swung:
        rep.error(gid, "preSwung goes with triplets, and only with them")
    if out.plain and (bars != 1 or out.bank or out.moves or any(out.fill_every) or any(out.turn_beats)):
        rep.error(gid, "a plain groove is one bar, without fills, turns or moves")
    # Fills as the engine has them today: only a one-bar groove that names a spacing.
    every = out.fill_every[1] or out.fill_every[2]
    if out.general_every is not None:
        every = out.general_every
        if not out.fills or bars != 1 or type(every) is not int or not 0 <= every <= 32:
            rep.error(gid, f"generalEvery {every!r}: 0 to 32, for a groove of one bar with fills of its own")
    out.general_every = every
    if bars == 1 and not out.flow and every:
        out.family = "jazz_tom" if out.div == 3 else FAMILY.get(out.bank)
    return out


def mark(gid: str, g: dict, m: dict, rep: Report) -> Groove:
    """One of today's grooves with its marks. Its own lanes keep their hits and their order."""
    bars, lanes, src = int(g.get("bars", 1)), [], 0
    for ln in g["lanes"]:
        src += 1
        L = Lane(LIMBS[ln["lane"]], ln["lane"], int(ln["div"]), len(ln["pat"]),
                 round(float(ln.get("vel", 1.0)) * 100), 7, src)
        L.hit = [HITS.index(c) for c in ln["pat"]]
        lanes.append(L)
    out = Groove(gid, {**g, **m}, lanes, False)
    out.family = g.get("fillFamily")
    if not m or ("fills" in m and not set(m) - {"fills", "fillEvery", "turnBeats"}):
        out.marked = False
        return out
    out.marked = True
    for mk in m.get("lanes", []):
        hit = [L for L in lanes if L.voice == mk["lane"]]
        if len(hit) != 1:
            rep.error(gid, f"marks name a lane it does not have: {mk['lane']}")
            continue
        L, where = hit[0], f"{gid} marks on {mk['lane']}"
        for key, dst in (("from", L.frm), ("lock", L.lock)):
            if key not in mk:
                continue
            s = clean(mk[key])
            if len(s) != L.steps:
                rep.error(where, f"{key} has {len(s)} steps, the lane {L.steps}")
                continue
            for i, ch in enumerate(s):
                if key == "from":
                    if (ch != ".") != (L.hit[i] != 0):
                        rep.error(where, f"from {ch!r} at step {i + 1} does not match the lane")
                    elif ch != ".":
                        if ch not in "01":
                            rep.error(where, f"from {ch} at step {i + 1}: a hit of today is 0 or 1")
                        dst[i] = int(ch) if ch in "012" else 0
                elif ch != ".":
                    if ch not in LOCKS[1:] or (ch == "p") != (L.hit[i] == 0):
                        rep.error(where, f"lock {ch!r} at step {i + 1} does not match the lane")
                    dst[i] = LOCKS.index(ch) if ch in LOCKS[1:] else 0
    for ad in m.get("add", []):
        src += 1
        if "1" in str(ad.get("tiers", "012")):
            rep.error(gid, "an added lane plays in the groove tier")
        lanes += split_lane(gid, ad, bars, src, rep)
    return out


# ---- checks -------------------------------------------------------------------------

def runs(slots16: set[int], total: int) -> int:
    """Longest run of 16ths in a ring of `total`."""
    if len(slots16) == total:
        return total
    best = 0
    for s in slots16:
        if (s - 1) % total in slots16:
            continue
        n = 1
        while (s + n) % total in slots16:
            n += 1
        best = max(best, n)
    return best


def check_hits(events: dict, total: int, *, double=False, extra_kicks=(), row=2) -> list[str]:
    """Rules 2, 3, 4 and 7 for one tier: slot -> [(limb, voice, ...)]."""
    bad = []
    voices = {e[1] for ev in events.values() for e in ev}
    for s in sorted(events):
        at = f"bar {s // SLOTS + 1} slot {s % SLOTS}"
        n = {}
        for e in events[s]:
            n[e[0]] = n.get(e[0], 0) + 1
        for limb in ("hand", "time", "kick", "pedal", "clap"):
            if n.get(limb, 0) > 1:
                bad.append(f"{n[limb]} {limb} hits at {at}")
        # A clap over a snare or a cross-stick is one stroke with two sounds, anywhere else a hand.
        clap = n.get("clap", 0)
        if clap and n.get("hand") and not any(e[1] in ("snare", "snare_xstick") for e in events[s]):
            bad.append(f"a clap and a tom at {at}")
        if n.get("perc", 0) > PERC_MOST:
            bad.append(f"{n['perc']} strokes of percussion at {at}")
        if sum(1 for e in events[s] if e[1].startswith("conga")) > 1:
            bad.append(f"two conga strokes at {at}")
        if sum(n.values()) - n.get("crash", 0) > STROKES_MOST:
            bad.append(f"{sum(n.values())} strokes at {at}")
        hands = max(n.get("hand", 0), clap) + n.get("time", 0) + n.get("crash", 0)
        if n.get("crash") and hands > 2:
            bad.append(f"{hands} hands with the crash at {at}")
        here = [e[1] for e in events[s]]
        if "hh_pedal" in here and any(h in here for h in HATS):
            bad.append(f"pedal and hat together at {at}")
        if len(set(here)) != len(here):
            bad.append(f"one voice twice at {at}")
    if "ride" in voices and any(h in voices for h in HATS):
        bad.append("hat and ride in one tier")
    if not double:
        kicks = {s // 3 for s in events if s % 3 == 0 and any(e[0] == "kick" for e in events[s])}
        kicks |= {s // 3 for s in extra_kicks if s % 3 == 0}
        r = runs(kicks, total // 3)
        if r > row:
            bad.append(f"{r} kicks in a row on 16ths" + (" with the optional ones" if extra_kicks else ""))
    return bad


def instrument(voice: str) -> str:
    return "congas" if voice.startswith("conga") else voice


def check_rolls(g: Groove, tier: int) -> list[str]:
    """A roll is one limb's for as long as it lasts. How fast a limb is does not count: it is a machine's."""
    bad, total, ev = [], SLOTS * g.bars, g.slots(tier)
    for ln in g.lanes:
        for i in range(ln.steps):
            if not ln.plays(tier, i) or not ln.roll[i]:
                continue
            steps = next(n for code, _, n in ROLLS.values() if code == ln.roll[i] & 7)
            at, last = i * 12 // ln.div, (i + steps) * 12 // ln.div
            if last > (at // SLOTS + 1) * SLOTS:
                bad.append(f"a roll over the bar line at step {i + 1} of {ln.voice}")
            if any(e[0] == ln.limb and (ln.limb != "perc" or instrument(e[1]) == instrument(ln.voice))
                   for s in range(at + 1, last) for e in ev.get(s % total, [])):
                bad.append(f"the {ln.limb} has a hit inside its roll at step {i + 1} of {ln.voice}")
    return bad


def optional_kicks(g: Groove, tier: int) -> set[int]:
    return {i * 12 // ln.div for ln in g.lanes if ln.limb == "kick" and ln.tiers >> tier & 1
            for i in range(ln.steps) if ln.lock[i] == 4}


def check_groove(g: Groove, high: float, rep: Report) -> None:
    total, g.row = SLOTS * g.bars, 1 if g.new and high > SPEED_ONE_FOOT else 2
    own = {b for b in check_hits(g.slots(1), total)} if not g.new else set()
    limbs, timers = [], []
    for t, tier in enumerate(TIERS):
        ev = g.slots(t)
        where = f"{g.id} {tier}"
        # What today's grooves break by themselves is not ours to change.
        judge = rep.error if g.new else rep.note
        for b in check_hits(ev, total, double=g.double, row=g.row):
            (rep.note if b in own else rep.error)(where, b)
        for b in check_rolls(g, t):
            rep.error(where, b)
        opt = optional_kicks(g, t)
        if t > 0 and opt and not g.double:
            before = check_hits(ev, total, row=g.row)
            for b in check_hits(ev, total, extra_kicks=opt, row=g.row):
                if b not in before:
                    rep.error(where, b)
        for ln in g.lanes:
            if ln.limb != "time" or not ln.tiers >> t & 1:
                continue
            mine = {i * 12 // ln.div for L in g.lanes if L.src == ln.src
                    for i in range(L.steps) if L.plays(t, i)}
            if ln.div == 4 and len(mine) == ln.steps and high > SPEED_ONE_HAND and not ln.alt:
                judge(where, f"all 16ths with one hand at {high:g} BPM")
            if ln.alt:
                for s in sorted(mine):
                    if s % 6 == 3 and any(e[0] == "hand" for e in ev.get(s, [])):
                        rep.error(where, f"the snare hand plays that hat: slot {s}")
        for bar in range(g.bars):
            ghosts = sum(1 for s, es in ev.items() if s // SLOTS == bar for e in es
                         if e[0] == "hand" and e[2] == 3)
            if ghosts > GHOSTS_A_BAR and not g.compound and not any(L.alt for L in g.lanes):
                judge(where, f"{ghosts} ghosts in bar {bar + 1}")
        limbs.append({l: sum(1 for es in ev.values() for e in es if e[0] == l)
                      for l in ("kick", "time", "pedal", "perc")})
        limbs[t]["hand"] = sum(1 for es in ev.values() if any(e[0] in ("hand", "clap") for e in es))
        second = {instrument(e[1]) for es in ev.values() for e in es if e[0] == "perc"}
        if len(second) > PERC_MOST:
            rep.error(where, f"{len(second)} percussion instruments: {', '.join(sorted(second))}")
        timers.append({e[1] for es in ev.values() for e in es if e[0] == "time"})
        hands = {e[1] for es in ev.values() for e in es if e[0] in ("hand", "clap")}
        rep.lines.append(f"  {g.id:18s} {tier:6s} kick {limbs[t]['kick']:2d}  hand {limbs[t]['hand']:2d}"
                         f"  time {limbs[t]['time']:2d}  foot {limbs[t]['pedal']:2d}"
                         f"  {'+'.join(sorted(timers[t])) or '-'} / {'+'.join(sorted(hands)) or '-'}"
                         + (f" / {'+'.join(sorted(second))} {limbs[t]['perc']}" if second else ""))
    for t in (0, 1):
        for limb in ("kick", "hand", "time", "pedal", "perc"):
            if limbs[t][limb] > limbs[t + 1][limb]:
                swapped = limb in ("time", "pedal") and timers[t] != timers[t + 1]
                (rep.note if swapped else rep.error)(
                    f"{g.id}", f"{limb} thins from {TIERS[t]} to {TIERS[t + 1]}: "
                    f"{limbs[t][limb]} to {limbs[t + 1][limb]}")
    if g.marked:
        prints = [sorted((s, e[1], e[2], *([r] if (r := e[3].roll[s * e[3].div // 12]) else [])) for s, es in g.slots(t).items() for e in es)
                  for t in range(3)]
        if g.plain:
            if (prints[0] == prints[1]) != (prints[1] == prints[2]):
                rep.error(g.id, "a plain groove has one part for all tiers, or three")
            if any(e[2] == 3 for tier in prints for e in tier):
                rep.error(g.id, "a plain groove has no ghost notes")
            g.marked = prints[0] != prints[1]
        elif prints[0] == prints[1] or prints[1] == prints[2]:
            rep.error(g.id, "two tiers play the same notes")
    if g.timeline and g.timeline not in ("hand", "time", "clave"):
        rep.error(g.id, f"timeline {g.timeline!r}")
    if g.timeline == "clave" and not any(L.voice == "clave" for L in g.lanes):
        rep.error(g.id, "timeline clave, and no clave lane")
    for name, v, ok in (("fillEvery", g.fill_every, range(0, 33)), ("turnBeats", g.turn_beats, (0, 1, 2))):
        if len(v) != 3 or any(x not in ok for x in v):
            rep.error(g.id, f"{name} {v}")


def warp(t: float, triplets: bool) -> float:
    """A place in beats as played over a triplet groove: swung 8ths."""
    if not triplets:
        return t
    b, x = divmod(t, 1.0)
    return b + (x * 4 / 3 if x < 0.5 else 2 / 3 + (x - 0.5) * 2 / 3)


def bass_onsets(fid: str, bass: dict) -> tuple[set[int], int]:
    """80-tick slots, and the bars they cover. Without the counter-line's drawn note."""
    v = bass[fid]
    if fid == "walking":
        return {0, 12, 24, 36}, 1
    if fid == "soul_counterline":
        return {0, 18, 24, 36, 42}, 1
    div, bars = int(v["div"]), int(v["bars"])
    return {i * 12 // div for i, x in enumerate(v["grid"]) if x != "."}, bars


def check_anchors(g: Groove, fid: str, bass: dict, who: str, rep: Report) -> list[int]:
    on, bars = bass_onsets(fid, bass)
    native3 = bass[fid].get("div") == 3
    have = set()
    for bar in range(g.bars):
        for s in on:
            if s // SLOTS == bar % bars:
                x = warp(s % SLOTS / 12, g.pre_swung and not native3)
                have.add(bar * SLOTS + round(x * 12))
    missing = [i * 12 // ln.div for ln in g.lanes if ln.limb == "kick"
               for i in range(ln.steps) if ln.lock[i] == 1 and i * 12 // ln.div not in have]
    if missing:
        steps = ", ".join(f"{s // SLOTS + 1}:{s % SLOTS * g.div // 12 + 1}" for s in missing)
        rep.error(g.id, f"anchors at bar:step {steps} have no note of {fid} ({who})")
    return missing


# ---- moves and fills ------------------------------------------------------------------

MOVE_LIMB = {"kick": "kick", "hand": "hand", "time": "time", "hh_pedal": "pedal"}


def move_result(g: Groove, mv: dict, bar: int, tier: int):
    """The events of the groove with a move in `bar`, or a reason why it may not stand there."""
    ev = {s: list(es) for s, es in g.slots(tier).items()}
    locks = {i * 12 // ln.div: ln.lock[i] for ln in g.lanes if ln.limb == "kick"
             for i in range(ln.steps) if ln.hit[i] and ln.tiers >> tier & 1 and ln.frm[i] <= tier}
    changed, three = False, bool(mv["_three"])
    if three != (g.div == 3):
        return None, "grid"
    for e in mv["e"]:
        lane, step, ch = e.split()
        limb, step = MOVE_LIMB[lane], int(step)
        s = bar * SLOTS + (step - 1) * 12 // (3 if three else 4)
        old = [x for x in ev.get(s, []) if x[0] == limb]
        if step == 1:
            return None, "step 1"
        if g.timeline == lane:
            return None, "timeline"
        if limb == "kick" and old and locks.get(s) in (1, 2):
            return None, "a fixed kick"
        if limb == "hand" and old and old[0][2] == 1 and s % 12 == 0:
            return None, "the backbeat"
        rest = [x for x in ev.get(s, []) if x[0] != limb]
        if ch == "-":
            new = []
        elif limb == "hand":
            new = [("hand", *HAND[ch], None)]
        elif limb == "time" and ch in "oF":
            new = [("time", "hh_open" if ch == "o" else "tom_floor", 1 if ch == "F" else 2, None)]
        elif limb == "time":
            base = {x[1] for es in g.slots(tier).values() for x in es if x[0] == "time"}
            if not base:
                return None, "nothing keeps time"
            v = "ride" if "ride" in base else "tom_floor" if base == {"tom_floor"} else "hh_closed"
            new = [("time", v, HITS.index(ch), None)]
        else:
            new = [(limb, "kick" if limb == "kick" else "hh_pedal", HITS.index(ch), None)]
        if [x[1:3] for x in old] != [x[1:3] for x in new]:
            changed = True
        ev[s] = rest + new
        # Alternating hands: a stroke on an even 16th takes the hat's place.
        if limb == "hand" and new and s % 6 == 3 and any(x[0] == "time" and x[3] and x[3].alt for x in ev[s]):
            ev[s] = [x for x in ev[s] if x[0] != "time"]
    if not changed:
        return None, "changes nothing"
    before = check_hits(g.slots(tier), SLOTS * g.bars, double=g.double, row=g.row)
    bad = [b for b in check_hits(ev, SLOTS * g.bars, double=g.double, row=g.row) if b not in before]
    return (None, bad[0]) if bad else (ev, "")


def check_moves(g: Groove, moves: dict, sets: dict, rep: Report) -> None:
    if not g.moves:
        if g.marked and not g.plain:
            rep.error(g.id, "no move set")
        return
    if g.moves not in sets:
        rep.error(g.id, f"unknown move set {g.moves!r}")
        return
    st, why = sets[g.moves], {}
    n = {"moves": 0, "turns": 0}
    for kind in n:
        for mid in st[kind]:
            mv = moves[mid]
            where = {b for b in ({"A": 0, "B": 1, "T": 1}[c] for c in mv["in"])}
            ok = False
            if "1" in str(mv.get("tiers", "012")):
                for bar in where:
                    ev, reason = move_result(g, mv, bar % g.bars, 1)
                    ok = ok or ev is not None
                    if ev is None:
                        why.setdefault(mid, reason)
            n[kind] += ok
            if ok:
                why.pop(mid, None)
    lost = ", ".join(f"{k} ({v})" for k, v in why.items())
    # Where percussion keeps the time there are no hats to turn round on.
    turns = 1 if any(L.limb == "perc" for L in g.lanes) else TURNS_MIN
    if n["moves"] < MOVES_MIN or n["turns"] < turns:
        rep.error(g.id, f"set {g.moves}: {n['moves']} moves and {n['turns']} turns stay valid "
                        f"(needs {MOVES_MIN} and {turns}); lost: {lost}")


def check_fills(fills: dict, rep: Report) -> None:
    banks = {f["bank"] for f in fills["fills"]}
    ids = set()
    for f in fills["fills"]:
        w, div, beats = f"fill {f['id']}", int(f["div"]), int(f["beats"])
        if f["id"] in ids:
            rep.error(w, "id used twice")
        ids.add(f["id"])
        steps = div * beats
        lane = {k: clean(f[k]) for k in ("hand", "hand2", "kick") if k in f}
        time = clean(f["time"]) if "time" in f else ""
        if time and time != "=":
            lane["time"] = time
        for k, s in lane.items():
            if len(s) != steps:
                rep.error(w, f"{k} has {len(s)} steps, the fill {steps}")
        if any(len(s) != steps for s in lane.values()):
            continue
        for k in ("hand", "hand2"):
            for i, ch in enumerate(lane.get(k, "")):
                if ch != "." and ch not in HAND:
                    rep.error(w, f"{k}: unknown hit {ch!r}")
        for i in range(steps):
            if lane.get("hand2", "." * steps)[i] != "." and (time == "=" or lane.get("time", "." * steps)[i] != "."):
                rep.error(w, f"three hands at step {i + 1}")
        last = any(s[-1] != "." for s in lane.values())
        if not last and not f.get("hole"):
            rep.error(w, "nothing on the last step and no hole")
        if last and f.get("hole"):
            rep.note(w, "marked as a hole, but the last step has a hit")
        if div == 4 and "kick" in lane and not f.get("doublePedal"):
            best = max(len(x) for x in "".join("k" if c != "." else " " for c in lane["kick"]).split(" "))
            if best > 2:
                rep.error(w, f"{best} kicks in a row on 16ths")
        if f.get("land") not in ("kick", "crash", "open", "none"):
            rep.error(w, f"landing {f.get('land')!r}")
        if f.get("e") not in (0, 1, 2) or beats not in (1, 2, 4):
            rep.error(w, "energy or length")
    for b, to in fills["fallback"].items():
        if b != "note" and (b not in banks or to not in banks):
            rep.error("fills", f"fallback {b} to {to}: unknown bank")


# ---- the whole set ----------------------------------------------------------------------

def short_comp(k: str, v: dict) -> dict:
    grid = ["."] * (int(v["div"]) * 4 * int(v["bars"]))
    for step, target, artic, acc in v["hits"]:
        if grid[step - 1] != ".":
            fail(f"comp {k}: step {step} twice")
        if target in ("drone", "deg_root", "deg_third", "deg_fifth"):
            fail(f"comp {k}: the target {target} makes no sound")
        grid[step - 1] = {"t": target, "a": artic, "acc": acc}
    if v.get("octave", 0) not in (-1, 0, 1, 2):
        fail(f"comp {k}: octave {v['octave']}, not -1 to 2")
    flags = set(v.get("flags", []))
    if flags - {"retarget", "line", "parallel", "constant"} or flags >= {"constant"} and "parallel" not in flags:
        fail(f"comp {k}: flags {v['flags']}")
    return {"label": v["label"], "div": v["div"], "bars": v["bars"], "grid": grid,
            "category": v.get("category", "keys_or_synth"), "noSwing": v["div"] == 3,
            **{k: k in flags for k in ("retarget", "line", "parallel", "constant")}, "octave": v.get("octave", 0)}


def bass_slide(k: str, step: int, slide: list, room: float) -> tuple[int, int]:
    """["glide", T]: from the pitch of the note before. ["scoop", N, T]: from N semitones below, above
    if N is negative. T in 16ths, down to a quarter of one."""
    if slide[0] == "glide" and len(slide) == 2:
        start = SLIDE_PREV
    elif slide[0] == "scoop" and len(slide) == 3 and slide[1] == int(slide[1]) and 1 <= abs(slide[1]) <= 12:
        start = -int(slide[1])
    else:
        fail(f"bass {k}: the slide {slide} on {step}: [\"glide\", T] or [\"scoop\", 1 to 12, T]")
    quarters = slide[-1] * 4
    if quarters != int(quarters) or not 1 <= quarters <= 4 * room:
        fail(f"bass {k}: the slide on {step} lasts {slide[-1]} 16ths: quarters of one, and at most the {room:g} "
             "to the next note")
    return start, int(quarters)


def short_bass(k: str, v: dict) -> dict:
    n = int(v["div"]) * 4 * int(v["bars"])
    grid, lens = ["."] * n, [0] * n
    given = v.get("len", [0] * len(v["hits"]))
    if len(given) != len(v["hits"]):
        fail(f"bass {k}: {len(given)} lengths for {len(v['hits'])} notes")
    slides = [(0, 0)] * n
    for i, ((step, iv, fl, *slide), length) in enumerate(zip(v["hits"], given)):
        room = (v["hits"][(i + 1) % len(given)][0] - step - 1) % n + 1
        if not 0 <= length <= room:
            fail(f"bass {k}: the note on {step} lasts {length} steps, {room} are free")
        lens[step - 1] = round(length * 10)
        if lens[step - 1] > LEN_MAX:
            fail(f"bass {k}: the note on {step} lasts {length} steps, a table entry holds "
                 f"{LEN_MAX / 10:g}; flag it h to hold it to the next note")
        if grid[step - 1] != "." or set(fl) - set("anght"):
            fail(f"bass {k}: step {step}")
        if slide:
            slides[step - 1] = bass_slide(k, step, slide[0], room * 4 / int(v["div"]))
        if "t" in fl and length:
            fail(f"bass {k}: the note on {step} is tied and has a length of {length}")
        if isinstance(iv, str) and iv not in PEDALS:
            fail(f"bass {k}: the note on {step} is {iv!r}, a pedal is one of {PEDALS}")
        pedal = iv if isinstance(iv, str) else None
        grid[step - 1] = {"iv": 0 if pedal else iv, "acc": "a" in fl, "g": "g" in fl,
                          "hold": "h" in fl or "t" in fl, "tie": "t" in fl, "pedal": pedal}
    return {"kind": "pattern", "label": v["label"], "div": v["div"], "bars": v["bars"], "grid": grid,
            "lens": lens, "slides": slides}


def is_drone(v: dict) -> bool:
    """A bass figure of tied notes alone. It is the same in every take."""
    return bool(v["hits"]) and all("t" in h[2] for h in v["hits"])


def check_parts(w: str, f: dict, comp: dict, rep: Report) -> None:
    """What a feel brings beside its patterns: a second chords part, drag, a drone, the drummer waiting."""
    if "second" in f:
        s = f["second"]
        if set(s) != {"comp", "level"} or len(s["comp"]) != 3:
            rep.error(w, 'second needs {"comp": [sparse, groove, full], "level": percent}')
            return
        if any(x is not None and x not in comp for x in s["comp"]) or s["comp"][1] is None:
            rep.error(w, f"second {s['comp']}: ids of chords patterns; null only in sparse and full")
        elif any(x and comp[x].get("category") == "drop" for x in s["comp"]):
            rep.error(w, f"second {s['comp']}: one is not playable on keys")
        elif any(x and comp[x].get("parallel") for x in (*s["comp"], *f.get("comp", []))):
            rep.error(w, f"second {s['comp']}: a second part finds its place beside a voicing, not beside a block")
        if not SECOND_PCT[0] <= s["level"] <= SECOND_PCT[1]:
            rep.error(w, f"second level {s['level']}, not {SECOND_PCT[0]} to {SECOND_PCT[1]}")
        if any(a and a == b for a, b in zip(s["comp"], f.get("comp", []))):
            rep.note(w, "the second part plays the pattern of the first")
    drag = f.get("drag", {})
    if set(drag) - {"chords", "bass"} or any(
            len(v) != 2 or any(type(x) is not int for x in v) or not 0 <= v[0] <= v[1] <= DRAG_MAX or v[1] == 0
            for v in drag.values()):
        rep.error(w, f'drag {drag}: {{"chords": [least, most], "bass": [...]}} in whole ms, 0 to {DRAG_MAX}')
    if f.get("drone") not in (None, "tonic", "fifth"):
        rep.error(w, f"drone {f['drone']!r}: tonic or fifth")
    if f.get("drummer", "in") not in ("in", "out"):
        rep.error(w, f"drummer {f['drummer']!r}: out, or leave it away")


def fastest(f: dict) -> int:
    """Of today's tempos and the next ones: a groove has to be playable in both."""
    return max(f["bpm"][2], f.get("bpmNext", f["bpm"])[2])


def same_band(st: str, rows: list, s, arr: dict, rep: Report) -> None:
    """Without the drummer a feel is its chords and its bass: names two feels that share both."""
    recipes = {**arr, **s.recipes}
    for t, tier in enumerate(TIERS):
        for nx in ("", "Next"):
            seen: dict[tuple, str] = {}
            for f in rows:
                near = next((k for x in (tier, "groove", "sparse", "full")
                             if (k := f"{st}:{f['id']}:{x}") in recipes), None)
                if near is None:
                    continue
                p = recipes[near]["picks"]
                comp, bass = p["comp"], p["bass"]
                if nx:
                    comp = f["compNext"][t] if "compNext" in f else comp
                    bass = f["bassNext"][t] if "bassNext" in f else bass
                other = seen.setdefault((comp, bass), f["id"])
                if other != f["id"]:
                    rep.note(f"{st}:{f['id']}", f"{tier}{', newer parts' if nx else ''}: chords and "
                                                f"bass of {other} ({comp}, {bass})")


class Stage2:
    """Everything the generator adds. Attributes: comp, bass (new entries), grooves (all, by id),
    recipes (new keys of arrangements.json), feels (rows by style), banks, move_sets."""


def load(folder: Path, comp: dict, bass: dict, drums: dict, arr: dict, styles: list,
         more=None) -> tuple[Stage2, Report]:
    """`more`: a new_styles.NewStyles, whose parts go after everything in feels.json."""
    with (folder / "feels.json").open(encoding="utf-8") as f:
        d = json.load(f)
    if more:
        for key, new in (("newComp", more.comp), ("newBass", more.bass), ("cells", more.cells),
                         ("grooves", more.grooves), ("styles", more.feels)):
            if taken := set(d[key]) & set(new):
                fail(f"{key}: {sorted(taken)} exist already")
            d[key].update(new)
        for st, rows in more.more_feels.items():
            d["styles"][st]["feels"] += rows
        more.feel_ids = {st: [f["id"] for f in x["feels"] if not f.get("hold")] for st, x in d["styles"].items()
                         if isinstance(x, dict)}
        for key in ("newBass", "grooves"): # the worked examples, which no feel plays
            if taken := set(d[key]) & set(more.samples[key]):
                fail(f"{key}: the examples {sorted(taken)} exist already")
            d[key].update(more.samples[key])
    with (folder / "fills.json").open(encoding="utf-8") as f:
        fills = json.load(f)
    rep, s = Report(), Stage2()
    s.fill_pool = dict(d.get("fills", {}))
    for new in (more.fills, more.samples.get("fills", {})) if more else ():
        if taken := set(s.fill_pool) & set(new):
            fail(f"fills: {sorted(taken)} exist already")
        s.fill_pool.update(new)
    s.users = {}  # groove -> [(style, the row of its feel, None for the plain drummer of the style)]
    skip = lambda x: {k: v for k, v in x.items() if k not in ("note", "why")}
    s.comp = {k: short_comp(k, v) for k, v in skip(d["newComp"]).items()}
    s.bass = {k: short_bass(k, v) for k, v in skip(d["newBass"]).items()}
    all_comp, all_bass = {**comp, **s.comp}, {**bass, **s.bass}
    if len(all_comp) != len(comp) + len(s.comp) or len(all_bass) != len(bass) + len(s.bass):
        fail("a new comp or bass id is taken")
    marks = skip(d["marks"])
    for k in marks:
        if k not in drums:
            rep.error("marks", f"unknown groove {k}")
    s.grooves = {k: mark(k, g, marks.get(k, {}), rep) for k, g in drums.items()}
    for k, g in d["grooves"].items():
        if k in s.grooves:
            fail(f"groove {k} exists already")
        s.grooves[k] = expand(k, g, d["cells"], rep)
    s.banks = sorted({f["bank"] for f in fills["fills"]})
    s.move_sets = list(skip(d["moveSets"]))
    for g in s.grooves.values():
        if g.marked and not g.plain and g.bank not in s.banks:
            rep.error(g.id, f"unknown fill bank {g.bank!r}")

    # -- feels
    s.recipes, s.feels, s.first = {}, {}, {}
    high: dict[str, float] = {}
    pairs: dict[tuple[str, str], str] = {}
    fs = skip(d["styles"])
    for st in fs:
        if st not in styles:
            rep.error("styles", f"unknown style {st}")
    samples = more.samples["grooves"] if more else {}
    used = set(samples)
    high.update({k: v["bpm"] for k, v in samples.items()})
    for st in styles:
        if st not in fs:
            rep.error(st, "no feels")
            continue
        rows, names, ids = [], set(), set()
        for n, f in enumerate(fs[st]["feels"]):
            w = f"{st}:{f['id']}"
            extra = set(f) - {"id", "name", "recipe", "comp", "bass", "drums", "drumsNext", "bpm",
                              "swing", "grid", "lean", "kitLevel", "compNext", "bassNext", "swingNext", "leanNext", "bpmNext", "nameNext",
                              "easeNext", "hold", "insteadOf", "loose", "looseNext", "strum", "strumNext",
                              "second", "drag", "drone", "drummer", "arp"}
            if extra:
                rep.error(w, f"unknown fields {sorted(extra)}")
            if len(f.get("nameNext", "")) > NAME_MAX or f.get("nameNext") in names:
                rep.error(w, f"name {f['nameNext']!r} is too long or used twice")
            if len(f["name"]) > NAME_MAX or f["name"] in names or f["id"] in ids:
                rep.error(w, f"name {f['name']!r} is too long or used twice")
            check_parts(w, f, all_comp, rep)
            names.add(f["name"])
            ids.add(f["id"])
            lo, start, hi = f["bpm"]
            for a, b, c in (f["bpm"], f.get("bpmNext", f["bpm"])):
                if not 40 <= a < b < c <= 240:
                    rep.error(w, f"tempo {[a, b, c]}")
            hi = fastest(f)
            if not 50 <= f["swing"] <= 67 or f["grid"] not in (8, 16):
                rep.error(w, f"swing {f['swing']} on {f['grid']}")
            lean, bounds = f["lean"], ((-5, 15), (-2, 2), (0, 16), (0, 8), (-6, 8))
            for x5 in (lean, f.get("leanNext", lean)):
                if len(x5) != 5 or any(not a <= x <= b for x, (a, b) in zip(x5, bounds)):
                    rep.error(w, f"lean {x5}")
            most = 0.12 * 15000 / hi
            if any(abs(x) > most for x in lean):
                rep.note(w, f"lean {lean} is held to {most:.1f} ms at {hi} BPM")
            if "recipe" in f:
                if f["recipe"] != f["id"] or f"{st}:{f['id']}:groove" not in arr:
                    rep.error(w, "recipe not in the arrangements")
                    continue
                figure = arr[f"{st}:{f['id']}:groove"]["picks"]["bass"]
                if "insteadOf" in f: # the style has a copy of a groove it shared
                    keys = [f"{st}:{f['id']}:{t}" for t in ("bare", *TIERS)]
                    mine = [k for k in keys if k in arr and arr[k]["picks"].get("drums") == f["insteadOf"]]
                    if not mine or f["drums"] not in s.grooves:
                        rep.error(w, f"no recipe plays {f['insteadOf']}, or there is no groove {f['drums']}")
                        continue
                    copies = {k: {**arr[k], "picks": {**arr[k]["picks"], "drums": f["drums"]}} for k in mine}
                    s.recipes.update(copies)
                    arr = {**arr, **copies}
                plays = {t: arr[k]["picks"].get("drums") for t in TIERS
                         if (k := f"{st}:{f['id']}:{t}") in arr}
                if plays.get("groove") != f["drums"]:
                    rep.error(w, f"drums {f['drums']}, but the recipe plays {plays.get('groove')}")
                plays = set(plays.values())
            else:
                if "insteadOf" in f:
                    rep.error(w, "insteadOf is for a feel with a recipe")
                for key, tab in (("comp", all_comp), ("bass", all_bass)):
                    if len(f[key]) != 3 or any(x not in tab for x in f[key]):
                        rep.error(w, f"{key} {f[key]}")
                figure, plays = f["bass"][1], {f["drums"]}
                for t, tier in enumerate(TIERS):
                    base = next(arr[k] for x in (tier, "groove", "sparse", "full")
                                if (k := f"{st}:default:{x}") in arr)
                    picks = {"comp": f["comp"][t], "bass": f["bass"][t]}
                    ens = dict(base.get("ensemble", {}))
                    ens["drums"] = "on" if f["drums"] else "off"
                    if f["drums"]:
                        picks["drums"] = f["drums"]
                    if f.get("hold"):
                        continue
                    s.recipes[f"{st}:{f['id']}:{tier}"] = {
                        "picks": picks, "ensemble": ens,
                        "extraCompLanes": base.get("extraCompLanes", [])}
            for key, tab in (("compNext", all_comp), ("bassNext", all_bass)):
                if key in f and (len(f[key]) != 3 or any(x not in tab for x in f[key])):
                    rep.error(w, f"{key} {f[key]}")
            for x in ("", "Next"):
                loose, strum = f.get("loose" + x, [0] * 4), f.get("strum" + x, 0)
                if len(loose) != 4 or not all(0 <= v <= 12 for v in loose) or not 0 <= strum <= 30:
                    rep.error(w, f"loose{x} {loose}, strum{x} {strum}")
            if f.get("arp", 0) not in ARP_RATES:
                rep.error(w, f"arp {f['arp']}, not one of {ARP_RATES}")
            if not 50 <= f.get("swingNext", 50) <= 67:
                rep.error(w, f"swingNext {f['swingNext']}")
            nxt = f.get("drumsNext")
            for gid in (plays | {nxt}) - {None}:
                if gid not in s.grooves:
                    rep.error(w, f"unknown groove {gid}")
                    continue
                used.add(gid)
                s.users.setdefault(gid, []).append((st, {**f, "swing": max(f["swing"], f.get("swingNext", 50))}))
                g = s.grooves[gid]
                high[gid] = max(high.get(gid, 0), hi)
                if g.pre_swung and (f["swing"], f["grid"]) != (67, 8):
                    rep.error(w, f"{gid} is on triplets, the feel swings {f['swing']} on {f['grid']}")
                if g.flow and g.timeline in ("hand", "clave") and f["swing"] != 50:
                    rep.error(w, f"{gid} carries a clave, the feel swings {f['swing']}")
            for gid in {f["drums"], nxt} - {None}:
                if gid in s.grooves and s.grooves[gid].marked:
                    if gid == nxt:
                        lean = f.get("leanNext", lean)
                    now = f.get("bassNext", [0, figure])[1] if gid == nxt else figure
                    pairs.setdefault((gid, now), w)
                    beats = s.grooves[gid]
                    if lean[2] > 4 and beats.new and any(
                            {"kick", "hand"} <= {e[0] for e in es if e[0] == "kick" or e[2] == 1}
                            for t in range(3) for sl, es in beats.slots(t).items()
                            if sl % SLOTS in (12, 36)):
                        (rep.note if n == 0 else rep.error)(w, f"the snare leans {lean[2]} ms where {gid} has a kick too")
                    back = {sl for sl, es in beats.slots(1).items() for e in es
                            if e[0] == "hand" and e[2] == 1}
                    if beats.new and len(back) <= beats.bars and start < 88:
                        rep.note(w, f"one backbeat a bar at {start} BPM")
            if f["grid"] == 16 and f["swing"] > 50 and "recipe" not in f:
                odd = [i for tab, k in ((all_comp, f["comp"][1]), (all_bass, f["bass"][1]))
                       if tab[k].get("div") == 4 for i, x in enumerate(tab[k]["grid"]) if x != "." and i % 2]
                if not odd:
                    rep.note(w, "swung 16ths, but neither chords nor bass has one")
            if f.get("hold"): # its cells and grooves are in the tables, the feel is not
                if f is not fs[st]["feels"][-1]:
                    rep.error(w, "only a style's last feel can be held back")
                rep.note(w, "held back, not in the tables")
                continue
            rows.append({**f, "drumsNext": nxt if nxt and nxt != f["drums"] else None})
        s.feels[st] = rows
        same_band(st, rows, s, arr, rep)
        known = [r["id"] for r in rows]
        s.first[st] = []
        for key in ("default", "defaultNext"):
            if (x := fs[st].get(key, fs[st].get("default", "default"))) not in known:
                rep.error(st, f"{key} {x!r} is no feel of this style")
                x = "default"
            s.first[st].append(known.index(x))
        if set(fs[st]) - {"feels", "default", "defaultNext", "kit", "later", "note", "why"}:
            rep.error(st, f"unknown fields {sorted(fs[st])}")
        if fs[st]["feels"][0]["id"] != "default":
            rep.error(st, "the first feel is not the default")
        olds = [k.split(":")[1] for k in arr if k.startswith(st + ":")]
        olds = list(dict.fromkeys(olds))
        if [r["id"] for r in rows[:len(olds)]] != olds:
            rep.error(st, f"today's feels {olds} would get other numbers")
    s.plain = dict(more.plain) if more else {}
    for st, gid in s.plain.items():
        if gid is None:
            continue
        if gid in used or not s.grooves[gid].plain:
            rep.error(st, f"{gid} is not a groove for the plain drummer alone")
        used.add(gid)
        s.users.setdefault(gid, []).extend((st, f) for f in s.feels[st])
        high[gid] = max(fastest(f) for f in s.feels[st])
        if s.grooves[gid].pre_swung:
            rep.error(st, f"{gid} is on triplets; the plain drummer plays under every feel")
        for f in s.feels[st]: # its kicks need no bass under them: nothing is anchored
            if f["swing"] == 67 and any(ln.hit[i] and i % ln.div * 2 % ln.div for ln in s.grooves[gid].lanes
                                        for i in range(ln.steps)):
                rep.error(st, f"{gid} has 16ths, and {f['id']} is on triplets")
    own_plain = more.feel_plain() if more else {}
    for (st, fid), gid in own_plain.items(): # one feel's own: only what that feel plays has to suit him
        f = next((f for f in s.feels[st] if f["id"] == fid), None)
        if f is None or gid in used or not s.grooves[gid].plain:
            rep.error(f"{st}:{fid}", f"{gid} is not a groove for the plain drummer alone")
            continue
        used.add(gid)
        s.users.setdefault(gid, []).append((st, f))
        high[gid] = fastest(f)
        if s.grooves[gid].pre_swung and (f["swing"], f["grid"]) != (67, 8):
            rep.error(f"{st}:{fid}", f"{gid} is on triplets, the feel is not")
    for gid in s.grooves:
        if gid not in used and s.grooves[gid].new:
            rep.error(gid, "no feel plays it")

    # -- grooves
    for gid, g in s.grooves.items():
        if g.plain and gid not in (*s.plain.values(), *own_plain.values()):
            rep.error(gid, "a plain groove that is no style's or feel's plain drummer")
        check_groove(g, high.get(gid, 0), rep)
    for (gid, figure), who in pairs.items():
        check_anchors(s.grooves[gid], figure, all_bass, who, rep)

    # -- moves and fills
    moves = skip(d["moves"])
    for k, v in moves.items():
        v["_three"] = k.startswith("3")
        if len(v["e"]) > 3 or any(x.split()[0] not in MOVE_LIMB for x in v["e"]):
            rep.error(f"move {k}", "edits")
    sets = skip(d["moveSets"])
    for k, v in sets.items():
        for m in v["moves"] + v["turns"]:
            if m not in moves:
                rep.error(f"move set {k}", f"unknown move {m}")
    for g in s.grooves.values():
        check_moves(g, moves, sets, rep)
    check_fills(fills, rep)
    for k, v in skip(d["bassJoin"]).items():
        w, pat = f"bassJoin {k}", clean(v)
        if k not in all_bass:
            rep.error(w, "unknown figure")
            continue
        div = 3 if len(pat) in (12, 24) else 4
        on, bars = bass_onsets(k, all_bass)
        for i, ch in enumerate(pat):
            slot = i * 12 // div
            if ch != "." and slot % (SLOTS * bars) not in on:
                rep.error(w, f"no note at step {i + 1}")
    return s, rep
