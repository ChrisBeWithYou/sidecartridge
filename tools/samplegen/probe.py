#!/usr/bin/env python3
"""Describe cached originals: format, length, onset, pitch and how fast they die away.

A help for writing recipe entries. It does not change anything.

Usage:
  probe.py FILE...                 files in the cache (or any audio file)
  probe.py --recipe FILE           every original a recipe names
  probe.py --source ID             every original the cache holds of one source
"""

from __future__ import annotations

import argparse
import math
import sys
from pathlib import Path

import numpy as np

# Run with "python -I": isolated mode leaves this folder off the path, so add it.
sys.path.insert(0, str(Path(__file__).resolve().parent))

import sgaudio as au  # noqa: E402
import sgcommon as sg  # noqa: E402


def describe(path: Path, at_s: float, lo: float, hi: float) -> str:
    frames, rate, fmt = au.read_audio(path)
    ch = frames.shape[1]
    x = au.to_mono(frames, "mix")
    corr = ""
    if ch == 2:
        a, b = frames[:, 0], frames[:, 1]
        den = math.sqrt(float(np.sum(a * a)) * float(np.sum(b * b)))
        corr = f" lr={float(np.sum(a * b)) / den:+.2f}" if den > 0 else ""
    peak = float(np.max(np.abs(x)))
    onset = au.find_onset(x, rate, -36.0, 1.0)
    hz, strength = au.detect_pitch(x, rate, onset + int(at_s * rate), lo, hi)
    note = ""
    if hz > 0:
        key = 69.0 + 12.0 * math.log2(hz / 440.0)
        near = int(round(key))
        note = f"{hz:8.2f} Hz {sg.note_name(near):>4} ({near}) {100 * (key - near):+4.0f}c r={strength:.2f}"
    levels = []
    ref = None
    for t in (0.02, 0.1, 0.25, 0.5, 1.0, 2.0, 4.0):
        a = onset + int(t * rate)
        seg = x[a: a + int(0.05 * rate)]
        if len(seg) < 100:
            levels.append("   -")
            continue
        rms = math.sqrt(float(np.mean(seg * seg)))
        ref = ref or rms
        levels.append(f"{au.db(rms / max(peak, 1e-9)):4.0f}")
    return (f"{rate} {ch}ch {fmt:<14} {len(x) / rate:5.2f}s on={onset / rate:5.3f} pk={au.db(peak):5.1f}{corr} | "
            f"{note} | dB@.02,.1,.25,.5,1,2,4: {' '.join(levels)}")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("files", nargs="*", type=Path)
    ap.add_argument("--recipe", type=Path)
    ap.add_argument("--source")
    ap.add_argument("--cache", type=Path, default=sg.default_cache())
    ap.add_argument("--at", type=float, default=0.2, help="seconds after the onset to read the pitch")
    ap.add_argument("--lo", type=float, default=25.0)
    ap.add_argument("--hi", type=float, default=2500.0)
    args = ap.parse_args()
    items = [(str(p), p) for p in args.files]
    if args.recipe:
        rec = sg.load_recipe(args.recipe)
        for ins in rec["instruments"]:
            for z in ins["zones"]:
                path = sg.original_path(args.cache, z["source"], z["orig"])
                items.append((z["id"], path or Path(f"{z['orig'][:16]} (not in the cache)")))
    if args.source:
        log = sg.read_json(args.cache / args.source / "fetch-log.json")
        for sha, rec in sorted(log.get("files", {}).items(), key=lambda kv: kv[1]["path"]):
            items.append((f"{sha[:8]} {Path(rec['path']).name}",
                          args.cache / args.source / "files" / sg.safe_relpath(rec["path"])))
    for label, path in items:
        try:
            print(f"{label[-44:]:<44} {describe(path, args.at, args.lo, args.hi)}")
        except Exception as e:  # noqa: BLE001
            print(f"{label[-44:]:<44} {type(e).__name__}: {e}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
