#!/usr/bin/env python3
"""Make the originals nobody recorded: our own notes, and sections mixed from single players.

  own.py --note build/win/tools/samplegen/Release/sc_own_note.exe [--check]

own-notes   notes of this project's engines (own_note.c plays one, straight from the voice)
            and the plain synthesis below.
own-mixes   sections built from the public-domain players in the cache; own.toml says which.

Both are written into the cache beside the fetched sources, with a log like theirs, so
process.py reads them the same way. Same inputs, same bytes: the recipe asks for each file by
its hash. --check makes them again and compares with what the recipe asks for; an engine whose
sound was changed since then differs, and its samples stay as they are until the recipe is
given the new hashes. Needs numpy; the mixes need the cache of originals.
"""
from __future__ import annotations

import argparse
import math
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))

import sgaudio as au  # noqa: E402
import sgcommon as sg  # noqa: E402

RATE = 48000        # of the notes
MIX_RATE = 44100
MADE = "2026-12-26"  # goes into the manifest as the date; change it with the hashes
FM, WAVE = 1, 2      # sc_engine_id
DANCE_KIT = 65       # SC_VOICE_KIT + SC_KIT_MACHINE

# folder, engine, voice (sc_voices.h), keys, velocity, seconds held
NOTES = (
    ("tine_piano", FM, 17, (36, 48, 55, 62, 69, 76, 84), .75, 5),
    ("reed_piano", FM, 18, (36, 48, 55, 62, 69, 76, 84), .75, 5),
    ("clav", FM, 19, (36, 48, 60, 72), .8, 3),
    ("drawbar_organ", FM, 21, (36, 48, 60, 72, 84), .8, 4),
    ("slap_bass", FM, 47, (28, 35, 43), .85, 3),
    ("steel_guitar", FM, 28, (40, 50, 59, 67, 76), .8, 4),
    ("choir", WAVE, 38, (48, 55, 62, 69, 76), .8, 6),
    ("warm_pad", WAVE, 37, (48, 60, 72), .8, 6),
)
# in the order of sc_band_drum_voice
DRUMS = ("kick", "snare", "xstick", "hh_closed", "hh_open", "hh_pedal", "ride", "crash",
         "tom_low", "tom_mid", "tom_hi", "tom_floor")

_t = np.arange(int(3 * RATE)) / RATE


def long_kick(key: int) -> np.ndarray:
    """A tuned long kick: a sine that drops two octaves, a tail of 0.9 s, soft drive."""
    f = sg.note_hz(key) * 2 ** (2.0 * np.exp(-_t / .022))
    y = np.sin(2 * np.pi * np.cumsum(f) / RATE) * np.exp(-_t / .9)
    y = np.tanh(1.8 * y) / np.tanh(1.8)
    y += .25 * np.sin(2 * np.pi * 1800 * _t) * np.exp(-_t / .002)
    return y * np.minimum(1, _t / .0008)


def log_drum(key: int) -> np.ndarray:
    """A hollow tuned knock: a carrier with a 2:1 and a 3.02:1 colour that die at once."""
    f = sg.note_hz(key) * 2 ** (.35 * np.exp(-_t / .018))
    ph = 2 * np.pi * np.cumsum(f) / RATE
    y = np.sin(ph + 1.9 * np.exp(-_t / .07) * np.sin(2 * ph)
               + .5 * np.exp(-_t / .015) * np.sin(3.02 * ph)) * np.exp(-_t / .42)
    return np.tanh(2.2 * y) * np.minimum(1, _t / .001)


def steel_pan(key: int) -> np.ndarray:
    """Tuned partials 1:2:3; the octave blooms after the stroke."""
    f = sg.note_hz(key)
    y = np.zeros_like(_t)
    for r, a, at, d in ((1, 1, .002, .55), (2.003, .85, .012, .40), (3.006, .35, .008, .22),
                        (4.02, .22, .003, .12), (5.3, .10, .001, .05)):
        y += a * np.sin(2 * np.pi * f * r * _t) * (1 - np.exp(-_t / at)) * np.exp(-_t / d)
    return y


SYNTH = (("kick_bass", long_kick, (28, 36)), ("log_drum", log_drum, (33, 45)),
         ("steel_pan", steel_pan, (60, 68, 76)))


def wav_bytes(y: np.ndarray, rate: int, folder: Path) -> bytes:
    y = np.asarray(y, dtype=np.float64)
    y = y * 0.9 / np.max(np.abs(y))
    p = folder / "x.wav"
    au.write_wav16(p, np.round(y * 32767).astype(np.int16), rate)
    return p.read_bytes()


def engine_note(exe: Path, engine: int, voice: int, key: int, vel: float, hold: float, total: float,
                folder: Path) -> np.ndarray:
    out = folder / "n.f32"
    subprocess.run([str(exe), str(engine), str(voice), str(key), str(int(vel * 65535)),
                    str(int(hold * RATE)), str(int(total * RATE)), str(out)], check=True)
    return np.fromfile(out, dtype="<f4").astype(np.float64)


def part(cache: Path, row: list, seconds: float, held: bool) -> np.ndarray:
    source, sha, root, key, cents, delay, level = row
    path = sg.original_path(cache, source, sha)
    if path is None:
        sg.die(f"original {sha[:16]} of {source} is not in the cache (run fetch.py)")
    frames, rate, _ = au.read_audio(path)
    x = au.highpass(au.to_mono(frames, "left"), rate, 30.0)
    x = x[au.find_onset(x, rate, -40, 1):]
    step = 2 ** ((key - root + cents / 100) / 12) * rate / MIX_RATE
    n = int(min(seconds * MIX_RATE, (len(x) - 64) / step))
    y = au.kaiser_sinc_resample(x, 0.0, step, n, .46 * min(1, 1 / step))
    a, b = (int(.4 * MIX_RATE), int(1.6 * MIX_RATE)) if held else (0, int(.35 * MIX_RATE))
    y /= math.sqrt(np.mean(y[a:b] ** 2))
    return np.concatenate([np.zeros(int(delay * MIX_RATE)), y * level])


def mix(cache: Path, m: dict) -> np.ndarray:
    ys = [part(cache, row, m["seconds"], m["held"]) for row in m["part"]]
    n = int(m["length"] * MIX_RATE) if m["length"] > 0 else min(len(y) for y in ys)
    out = np.zeros(n)
    for y in ys:
        k = min(n, len(y))
        out[:k] += y[:k]
    return out


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--note", type=Path, required=True, help="the built own_note.c")
    ap.add_argument("--cache", type=Path, default=sg.default_cache())
    ap.add_argument("--check", action="store_true", help="write nothing; compare with the recipe")
    args = ap.parse_args()
    sources = sg.load_sources(sg.ROOT / sg.SOURCES_FILE)
    wanted = {}
    for ins in sg.load_recipe(sg.ROOT / sg.RECIPE_FILE)["instruments"]:
        for z in ins["zones"]:
            wanted.setdefault(z["source"], set()).add(z["orig"])
    made: dict[str, dict[str, tuple[bytes, str]]] = {"own-notes": {}, "own-mixes": {}}
    with tempfile.TemporaryDirectory() as t:
        tmp = Path(t)
        notes = made["own-notes"]
        for name, engine, voice, keys, vel, hold in NOTES:
            for k in keys:
                y = engine_note(args.note, engine, voice, k, vel, hold, hold + .2, tmp)
                notes[f"{name}/{k}.wav"] = (wav_bytes(y, RATE, tmp), f"engine {engine}, voice {voice}, key {k}")
        for i, slot in enumerate(DRUMS):
            y = engine_note(args.note, FM, DANCE_KIT, i, .9, 2.5, 3, tmp)
            notes[f"dance_kit/{slot}.wav"] = (wav_bytes(y, RATE, tmp), f"engine {FM}, kit {DANCE_KIT}, drum {i}")
        for name, fn, keys in SYNTH:
            for k in keys:
                notes[f"{name}/{k}.wav"] = (wav_bytes(fn(k), RATE, tmp), f"{fn.__name__}({k})")
        for m in sg.load_toml(sg.ROOT / sg.OWN_FILE)["mix"]:
            for row in m["part"]:
                if row[0] not in sources["own-mixes"]["made_of"]:
                    sg.die(f"{m['file']}: {row[0]} is not in made_of of own-mixes")
            made["own-mixes"][m["file"]] = (wav_bytes(mix(args.cache, m), MIX_RATE, tmp),
                                            f"mix of {len(m['part'])} notes")
    bad = 0
    for sid, files in made.items():
        hashes = {sg.sha256_bytes(d): rel for rel, (d, _) in files.items()}
        for sha in sorted(wanted.get(sid, set()) - set(hashes)):
            print(f"{sid}: the recipe asks for {sha[:16]}, which is not what comes out now")
            bad += 1
        for sha in sorted(set(hashes) - wanted.get(sid, set())):
            print(f"{sid}: {hashes[sha]} is {sha}, which the recipe does not ask for")
            bad += 1
        print(f"{sid}: {len(files)} files")
        if args.check:
            continue
        log = {"source": sid, "revision": sources[sid]["revision"], "licence": {},
               "gate": {"pass": True, "checked": MADE}, "files": {}}
        for rel, (d, how) in files.items():
            p = args.cache / sid / "files" / sg.safe_relpath(rel)
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_bytes(d)
            log["files"][sg.sha256_bytes(d)] = {"path": rel, "url": "", "date": MADE, "size": len(d), "how": how}
        sg.write_json(args.cache / sid / "fetch-log.json", log)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
