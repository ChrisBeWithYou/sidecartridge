#!/usr/bin/env python3
"""Makes core/src/sc_pcm_data.c and .h: the drum samples of the sampled kits.

    python -I tools/pcmgen/gen_pcm.py --hit PATH/TO/sc_hit            write the tables
    python -I tools/pcmgen/gen_pcm.py --hit PATH/TO/sc_hit --check    compare with the committed ones

Standard library only, no network. Everything it reads is in this repository:

  ("hit", engine, kit, drum, velocity)  a hit of one of our own synthesised kits, straight from the
                                        voice, by the program sc_hit (tools/pcmgen/hit.c)
  ("rec", zone)                         a recording of the dry kit in core/src/samples/, whose
                                        source and licence are in third_party/samples/MANIFEST.md
                                        (public domain, no credit asked for)

README.md beside this file says more. A change to a synthesised kit used here changes the tables:
the test `pcm_tables` then fails until they are made again.
"""
from __future__ import annotations

import argparse
import hashlib
import math
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "samplegen"))
import sgbank   # noqa: E402
import sgcodec  # noqa: E402

RATE = 48000
DELTA_HZ = 1789773.0 / 54.0   # the fastest documented clock of a one-bit channel
CHIP, FM = 0, 1
KICK, SNARE, TOM_LOW = 0, 1, 8
OWN, TIGHT, MACHINE = 0, 64, 65

# layers: (source, level, delay in ms, high-pass Hz or 0, low-pass Hz or 0)
# start: ms cut from the front of the sum. drive: how hard it is pushed into a soft clip.
# push: how much louder the one-bit version is written; it cannot follow loud highs and loses level.
SAMPLES = [
    dict(name="hard_kick", hz=8000, length=0.22, fade=0.05, drive=2.6, start=0.0, layers=[
        (("hit", FM, TIGHT, KICK, 60000), 0.90, 0.0, 0, 0),
        (("hit", CHIP, OWN, KICK, 60000), 0.35, 0.0, 300, 0),
        (("rec", "dry_kit_kick"), 0.45, 0.0, 60, 0)]),
    dict(name="hard_snare", hz=11025, length=0.20, fade=0.06, drive=3.0, push=2.2, start=0.0, layers=[
        (("hit", FM, TIGHT, SNARE, 60000), 0.60, 0.0, 0, 0),
        (("hit", CHIP, OWN, SNARE, 60000), 0.75, 0.0, 700, 0),
        (("rec", "dry_kit_snare"), 0.80, 0.0, 0, 0)]),
    dict(name="hard_tom", hz=8000, length=0.32, fade=0.10, drive=2.2, start=0.0, layers=[
        (("hit", FM, OWN, TOM_LOW, 60000), 0.70, 0.0, 0, 0),
        (("rec", "dry_kit_tom_low"), 0.70, 0.0, 0, 0)]),
    dict(name="real_kick", hz=8000, length=0.26, fade=0.08, drive=0.8, start=1.2, layers=[
        (("rec", "dry_kit_kick"), 1.0, 0.0, 0, 0)]),
    dict(name="real_snare", hz=11025, length=0.24, fade=0.08, drive=1.6, push=1.6, start=0.9, layers=[
        (("rec", "dry_kit_snare"), 1.0, 0.0, 0, 0)]),
    dict(name="real_tom", hz=8000, length=0.38, fade=0.12, drive=0.8, start=0.9, layers=[
        (("rec", "dry_kit_tom_low"), 1.0, 0.0, 0, 0)]),
]


def steady(x: float) -> float:
    """Drops the last digits, where one maths library may differ from another."""
    return round(x, 9)


def resample(x: list[float], src: float, dst: float) -> list[float]:
    """Windowed sinc, 24 zero crossings to a side, cut a little under the lower half rate."""
    if src == dst:
        return list(x)
    cut = 0.92 * min(1.0, dst / src)
    reach = 24.0 / cut
    out = []
    for i in range(int(len(x) * dst / src)):
        at = i * src / dst
        acc = 0.0
        for k in range(max(0, math.ceil(at - reach)), min(len(x) - 1, math.floor(at + reach)) + 1):
            d = k - at
            t = math.pi * d * cut
            w = 0.5 + 0.5 * math.cos(math.pi * d / reach)
            acc += x[k] * w * (math.sin(t) / t if t else 1.0)
        out.append(steady(acc * cut))
    return out


def low_pass(x: list[float], hz: float) -> list[float]:
    k = 1.0 - math.exp(-2.0 * math.pi * hz / RATE)
    y, out = 0.0, []
    for v in x:
        y += k * (v - y)
        out.append(y)
    return out


class Sources:
    def __init__(self, hit: str):
        self.hit = hit
        self.arrays = sgbank.read_bank(ROOT / "core" / "src" / "samples")
        self.rate = {z["id"]: z["rate_q16"] / 65536.0 for z in self.arrays["zones"]}
        self.seen: dict[tuple, list[float]] = {}

    def get(self, src: tuple) -> list[float]:
        if src not in self.seen:
            if src[0] == "hit":
                args = [self.hit, *(str(v) for v in src[1:]), str(RATE // 2)]
                run = subprocess.run(args, capture_output=True, text=True, check=True)
                self.seen[src] = [int(v) / 8388608.0 for v in run.stdout.split()]
            else:
                pcm, _ = sgcodec.decode(self.arrays["arrays"][src[1]])
                self.seen[src] = resample([v / 32768.0 for v in pcm], self.rate[src[1]], RATE)
        return self.seen[src]


def mixed(spec: dict, sources: Sources) -> list[float]:
    """The layers together at RATE, driven, cut, faded, peak 1."""
    skip = round(spec["start"] * 0.001 * RATE)
    n = round(spec["length"] * RATE)
    y = [0.0] * (n + skip)
    for src, level, delay, hp, lp in spec["layers"]:
        x = sources.get(src)
        peak = max(abs(v) for v in x)
        x = [v / peak for v in x]
        if hp:
            x = [a - b for a, b in zip(x, low_pass(x, hp))]
        if lp:
            x = low_pass(x, lp)
        off = round(delay * 0.001 * RATE)
        for i in range(max(0, off), min(len(y), len(x) + off)):
            y[i] += level * x[i - off]
    y = y[skip:]
    d = spec["drive"]
    y = [v * d / (1.0 + abs(v * d)) for v in y]
    fade = round(spec["fade"] * RATE)
    for i in range(fade):
        t = (i + 1) / fade
        y[n - fade + i] *= (1.0 - t) * (1.0 - t)
    peak = max(abs(v) for v in y)
    return [steady(v / peak) for v in y]


def held(y: list[float], hz: int) -> bytes:
    x = resample(y, RATE, hz)
    peak = max(abs(v) for v in x)
    return bytes(min(255, max(1, 128 + math.floor(steady(v / peak * 126.0) + 0.5))) for v in x)


def delta(y: list[float], push: float) -> tuple[bytes, int]:
    """One bit a step, chosen so that the counter follows the sample as closely as it can."""
    x = resample(low_pass(y, 9000.0), RATE, DELTA_HZ)
    peak = max(abs(v) for v in x)
    x = [max(-62.0, min(62.0, v / peak * 60.0 * push)) for v in x]
    counter, bits = 64, []
    for v in x:
        want = 64.0 + v
        up = steady(want - counter) > 0.0
        bits.append(1 if up else 0)
        counter = min(counter + 2, 127) if up and counter <= 125 else counter if up else counter - 2 if counter >= 2 else counter
    count = len(bits)
    bits += [0] * (-count % 8)
    return bytes(sum(b << k for k, b in enumerate(bits[i:i + 8])) for i in range(0, len(bits), 8)), count


def rows(data: bytes) -> str:
    return "\n".join("    " + ",".join(str(v) for v in data[i:i + 24]) + "," for i in range(0, len(data), 24))


def note(spec: dict) -> str:
    engines = {CHIP: "8-bit", FM: "FM"}
    kits = {OWN: "own", TIGHT: "tight", MACHINE: "machine"}
    parts = []
    for src, *_ in spec["layers"]:
        parts.append(f"{engines[src[1]]} {kits[src[2]]} kit" if src[0] == "hit" else f"recording {src[1]}")
    return ", ".join(parts)


def build(hit: str) -> tuple[str, str]:
    sources = Sources(hit)
    head = "/* Generated by tools/pcmgen/gen_pcm.py. Do not edit by hand. */"
    c, total = [head, '#include "sc_pcm_data.h"', ""], 0
    h = [head, "#ifndef SC_PCM_DATA_H", "#define SC_PCM_DATA_H", "", '#include "sc_pcm.h"', "",
         f"#define SC_PCM_DELTA_HZ {DELTA_HZ!r}", ""]
    for spec in SAMPLES:
        y = mixed(spec, sources)
        a, (b, count), name = held(y, spec["hz"]), delta(y, spec.get("push", 1.0)), spec["name"]
        total += len(a) + len(b)
        sha = hashlib.sha256(a + b).hexdigest()[:16]
        c += [f"/* {name}: {note(spec)}. {len(a)} + {len(b)} bytes, {sha}. */",
              f"static const uint8_t k_{name}[{len(a)}] = {{", rows(a), "};",
              f"static const uint8_t k_{name}_delta[{len(b)}] = {{", rows(b), "};",
              f"const sc_pcm_sample sc_pcm_{name} = {{ k_{name}, k_{name}_delta, {len(a)}u, {count}u, {spec['hz']}u }};",
              ""]
        h.append(f"extern const sc_pcm_sample sc_pcm_{name};")
    h += ["", f"#define SC_PCM_BYTES {total} /* all of them */", "", "#endif /* SC_PCM_DATA_H */"]
    return "\n".join(c), "\n".join(h) + "\n"


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--hit", required=True, help="the built sc_hit program")
    ap.add_argument("--check", action="store_true", help="write nothing; fail if the tables differ")
    args = ap.parse_args()
    c, h = build(args.hit)
    bad = 0
    for path, text in ((ROOT / "core/src/sc_pcm_data.c", c), (ROOT / "core/src/sc_pcm_data.h", h)):
        if args.check:
            if path.read_text(encoding="ascii") != text:
                print(f"{path.name} is not what the generator makes", file=sys.stderr)
                bad = 1
        else:
            path.write_text(text, encoding="ascii", newline="\n")
    print("the drum samples are up to date" if args.check and not bad else "written" if not bad else "FAILED")
    return bad


if __name__ == "__main__":
    sys.exit(main())
