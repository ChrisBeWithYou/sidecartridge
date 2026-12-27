"""Writes core/src/sc_wave_tables.h: the single-cycle waves of the wavetable engine.

Usage: python tools/wavegen/gen_wave_tables.py

Each wave is a list of harmonic strengths, summed from sines offline, so nothing in a table
can alias. It is stored once per octave (level): level 0 holds 256 harmonics and every level
after it half as many. The engine picks the richest level whose top harmonic still fits.

All harmonics start in sine phase, so blending two waves only moves the strengths. Every wave
has the same RMS, so blending does not change the level either. Entries are 16-bit; each
level ends with a copy of its first entry, which the interpolation reads.

Long tables (k_wl) are rows of 6 to 16 waves made to be travelled through, for the sounds that do
nothing else. They follow the same two rules, so a blend of neighbours is a shape between them, and
have the same RMS. To save room they start at 128 harmonics and use shorter cycles where that costs
nothing audible: 5136 bytes a wave instead of 7954.

The tables are committed so that every build plays the same bits, whatever its libm.
"""
import math
from pathlib import Path

OUT = Path(__file__).resolve().parents[2] / "core" / "src" / "sc_wave_tables.h"

# (harmonics, table bits): at least four entries per cycle of the top harmonic
LEVELS = [(256, 10), (128, 10), (64, 9), (32, 9), (16, 8), (8, 8), (4, 7), (2, 7), (1, 7)]
TOP = LEVELS[0][0]


def pulse(duty):
    return lambda h: abs(math.sin(math.pi * h * duty)) / h


def partials(**strength):
    table = {int(k[1:]): v for k, v in strength.items()}
    return lambda h: table.get(h, 0.0)


def formants(tilt, *peaks):
    """A falling spectrum under resonances (harmonic, width in octaves, strength)."""
    def f(h):
        env = 0.05 + sum(s * math.exp(-(math.log2(h / c) / w) ** 2) for c, w, s in peaks)
        return env * h ** -tilt
    return f


WAVES = [
    ("SINE", partials(h1=1.0)),
    ("TRIANGLE", lambda h: 1.0 / (h * h) if h & 1 else 0.0),
    ("SAW", lambda h: 1.0 / h),
    ("SQUARE", lambda h: 1.0 / h if h & 1 else 0.0),
    ("PULSE_25", pulse(0.25)),
    ("PULSE_12", pulse(0.125)),
    ("HOLLOW", partials(h1=1.0, h2=0.45, h3=0.30, h4=0.22, h6=0.14, h8=0.10, h12=0.05)),
    ("GLASS", partials(h1=1.0, h2=0.30, h4=0.42, h7=0.24, h12=0.15, h19=0.08, h28=0.04)),
    ("BELL", partials(h1=0.9, h3=0.50, h5=0.20, h8=0.40, h13=0.28, h21=0.18, h34=0.10, h47=0.05)),
    ("GROWL", lambda h: math.exp(-((h - 3.0) / 3.2) ** 2) + 0.35 / h),
    ("VOWEL_O", formants(0.5, (1.5, 0.8, 1.0), (4.0, 0.45, 1.2), (24.0, 0.5, 0.25))),
    ("VOWEL_A", formants(0.4, (1.0, 0.5, 0.7), (7.0, 0.40, 1.3), (12.0, 0.35, 1.0),
                         (28.0, 0.4, 0.5))),
    ("VOWEL_E", formants(0.3, (1.0, 0.6, 0.9), (3.0, 0.35, 0.8), (20.0, 0.30, 1.0),
                         (30.0, 0.30, 0.9))),
]

# ---- Long tables -----------------------------------------------------------------------

LONG_LEVELS = [(128, 10), (64, 9), (32, 8), (16, 8), (8, 7), (4, 7), (2, 7), (1, 7)]


def bump(h, centre, width):
    return math.exp(-(math.log2(h / centre) / width) ** 2)


def sweep(k):
    """A ringing edge that climbs five octaves of harmonics, with a fainter one ahead of it."""
    edge = 2.0 ** (k * 0.33)
    def f(h):
        body = 1.0 / h if h <= edge else (edge / h) ** 3 / h
        return body + (1.1 * bump(h, edge, 0.30) + 0.45 * bump(h, 2.7 * edge, 0.28)) / h ** 0.45
    return f


def sync(k):
    """A saw restarted by one below it, 1 to 11 times as fast, from a round one to a torn one. The
    fundamental keeps its share, so that the note never jumps an octave."""
    ratio, n = 11.0 ** (k / 11.0), 8192
    x = [2.0 * math.modf(ratio * (i + 0.5) / n)[0] - 1.0 for i in range(n)]
    cos_n = [math.cos(2.0 * math.pi * i / n) for i in range(n)]
    def f(h):
        re = sum(x[i] * cos_n[h * i % n] for i in range(n))
        im = sum(x[i] * cos_n[(h * i + n // 4) % n] for i in range(n))
        tear = math.hypot(re, im) / n * math.pi * h ** (-0.9 * (1.0 - k / 11.0))
        tear *= 1.0 + 2.0 * k / 11.0 * bump(h, ratio, 0.45)
        return max(tear, 0.5) if h == 1 else tear
    return f


# oo oh aw ah a eh ay ee: three resonances each, in harmonics (they go with the pitch), and how
# strong the upper two are.
MOUTHS = [(1.2, 2.6, 9.0, 0.22, 0.02), (1.6, 3.0, 9.6, 0.50, 0.04), (2.2, 3.6, 10.0, 0.75, 0.08),
          (3.0, 4.8, 10.4, 0.90, 0.20), (2.7, 6.2, 10.4, 0.85, 0.35), (2.1, 7.4, 11.0, 0.80, 0.45),
          (1.6, 8.8, 12.0, 0.80, 0.55), (1.1, 10.2, 13.5, 0.85, 0.65)]


def mouth(k):
    a, b, c, second, third = MOUTHS[k]
    return lambda h: (0.008 + bump(h, a, 0.42) + second * bump(h, b, 0.24) +
                      third * bump(h, c, 0.18)) * h ** -0.45


# Partials of a big bell in tenths of its pitch: the wave is played ten times too low, so whole
# harmonics can stand where no harmonic of the note is. (harmonic, at the strike, how fast it goes)
CHIME = [(5, 0.40, 0.03), (10, 0.80, 0.08), (12, 0.65, 0.12), (15, 0.35, 0.45), (20, 1.0, 0.30),
         (25, 0.40, 0.85), (30, 0.70, 0.65), (40, 0.65, 0.85), (53, 0.50, 1.1), (67, 0.40, 1.3),
         (84, 0.30, 1.6), (101, 0.20, 1.9)]


def chime(k):
    table = {h: a * math.exp(-k * r) for h, a, r in CHIME}
    return lambda h: table.get(h, 0.0)


# A few partials far apart over the fundamental; every wave is a different handful.
HANDFULS = [(2, 3), (3, 5, 7), (4, 7, 11), (5, 9, 14), (7, 12, 19), (9, 16, 25), (12, 21, 33),
            (16, 28, 43)]


def prism(k):
    table = {1: 0.8, **{h: a for h, a in zip(HANDFULS[k], (0.75, 0.55, 0.40))}}
    return lambda h: table.get(h, 0.0)


def bloom(k):
    """Odd harmonics only, then the even ones come in, then the top."""
    even, tilt = min(1.0, k / 3.0), 2.0 - 0.26 * k
    return lambda h: ((1.0 if h & 1 else even) * h ** -tilt +
                      0.16 * max(0, k - 2) * bump(h, 9.0, 0.6))


LONG = [("SWEEP", 16, sweep), ("SYNC", 12, sync), ("MOUTH", 8, mouth), ("CHIME", 6, chime),
        ("PRISM", 8, prism), ("BLOOM", 6, bloom)]


def build(f, sizes):
    """One wave at every level, RMS 1."""
    amp = [f(h) for h in range(1, sizes[0][0] + 1)]
    rms = math.sqrt(sum(a * a for a in amp) / 2.0)
    amp = [a / rms for a in amp]
    levels = []
    for harmonics, bits in sizes:
        n = 1 << bits
        sine = [math.sin(2.0 * math.pi * i / n) for i in range(n)]
        used = [(h, amp[h - 1]) for h in range(1, harmonics + 1) if amp[h - 1] > 1e-7]
        levels.append([sum(a * sine[h * i % n] for h, a in used) for i in range(n)])
    return levels


waves = [(name, build(f, LEVELS)) for name, f in WAVES]
long_waves = [(f"{name} {k}", build(f(k), LONG_LEVELS)) for name, n, f in LONG for k in range(n)]

peak = max(abs(x) for _, levels in waves for lv in levels for x in lv)
rms_out = math.floor(0.995 / peak * 1000.0) / 1000.0
length = sum((1 << bits) + 1 for _, bits in LEVELS)


def offsets_of(sizes):
    offsets, at = [], 0
    for _, bits in sizes:
        offsets.append(at)
        at += (1 << bits) + 1
    return ", ".join(map(str, offsets))


def rows(table, length):
    lines = []
    for k, (name, levels) in enumerate(table):
        flat = []
        for lv in levels:
            q = [int(math.floor(x * rms_out * 32768.0 + 0.5)) for x in lv]
            flat += q + q[:1]
        assert len(flat) == length and max(map(abs, flat)) < 32768, name
        lines.append(f"    {{ /* {name} */")
        lines += ["    " + ",".join(map(str, flat[i:i + 24])) + ("," if i + 24 < length else "")
                  for i in range(0, length, 24)]
        lines.append("    }" + ("," if k + 1 < len(table) else ""))
    return lines


long_length = sum((1 << bits) + 1 for _, bits in LONG_LEVELS)

out = ["/* Generated by tools/wavegen/gen_wave_tables.py. Do not edit by hand. */",
       "#ifndef SC_WAVE_TABLES_H", "#define SC_WAVE_TABLES_H", "", "#include <stdint.h>", "",
       "enum {"]
out += [f"    WT_{name}," for name, _ in waves]
out += ["    WT_WAVES", "};", "",
        f"#define WT_LEVELS {len(LEVELS)}",
        f"#define WT_LENGTH {length} /* entries per wave, all levels */",
        f"#define WT_TOP    {TOP}  /* harmonics of level 0; each level halves them */",
        f"#define WT_RMS    {rms_out:.3f}f /* of every wave, with 32768 as 1 */", "",
        "static const uint8_t k_wt_bits[WT_LEVELS] = { " +
        ", ".join(str(b) for _, b in LEVELS) + " };",
        "static const uint16_t k_wt_offset[WT_LEVELS] = { " +
        offsets_of(LEVELS) + " };", "",
        "static const int16_t k_wt[WT_WAVES][WT_LENGTH] = {"]
out += rows(waves, length)
out += ["};", "",
        "/* Long tables: rows of waves to travel through. Level n here goes with level n + 1 above. */",
        "enum {"]
at = 0
for name, n, _ in LONG:
    out.append(f"    WL_{name} = {at}, WL_{name}_COUNT = {n},")
    at += n
out += [f"    WL_WAVES = {at}", "};", "",
        f"#define WL_LEVELS {len(LONG_LEVELS)}",
        f"#define WL_LENGTH {long_length}", "",
        "static const uint8_t k_wl_bits[WL_LEVELS] = { " +
        ", ".join(str(b) for _, b in LONG_LEVELS) + " };",
        "static const uint16_t k_wl_offset[WL_LEVELS] = { " + offsets_of(LONG_LEVELS) + " };", "",
        "static const int16_t k_wl[WL_WAVES][WL_LENGTH] = {"]
out += rows(long_waves, long_length)
out += ["};", "", "#endif /* SC_WAVE_TABLES_H */", ""]
OUT.write_text("\n".join(out), encoding="ascii", newline="\n")
print(f"{len(waves)} waves, {length} entries each, {2 * length * len(waves)} bytes, "
      f"RMS {rms_out}")
for name, levels in waves:
    print(f"  {name:9} peak {max(abs(x) for x in levels[0]) * rms_out:.3f}")
print(f"{len(long_waves)} long-table waves, {long_length} entries each, "
      f"{2 * long_length * len(long_waves)} bytes")
for name, n, _ in LONG:
    top = max(abs(x) for w, levels in long_waves if w.split()[0] == name for x in levels[0])
    print(f"  {name:9} {n:2} waves, {2 * long_length * n} bytes, peak {top * rms_out:.3f}")
