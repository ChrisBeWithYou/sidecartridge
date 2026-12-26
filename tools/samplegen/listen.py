#!/usr/bin/env python3
"""Render listening files from the shipped sample data.

Reads the committed C sources back (not a fresh build), decodes every zone with the
reference decoder and plays it through the four-point interpolation, as an engine
voice would. Writes 16-bit mono WAV files:

  <instrument>_chromatic.wav  every semitone from just under the lowest root to just
                              over the highest, so every zone and every zone border
                              is heard; decaying instruments die away at the rate the
                              zone table gives
  <instrument>_held.wav       each zone's root held for 6 seconds with nothing but
                              the loop sounding: what a loop click or a wobble
                              would be heard in
  <instrument>_hits.wav       kits: every slot at its own pitch
  ab_<zone>.wav               with the cache of originals: the original (same
                              channel, from the same onset, level matched), a gap,
                              then the shipped zone at its root

Needs numpy; the A/B files also need the cache and what process.py needs.

Usage:
  listen.py --out DIR [--rate 48000] [--only INSTRUMENT ...] [--ab ZONE ...] [--cache DIR]
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))

import sgaudio as au  # noqa: E402
import sgbank  # noqa: E402
import sgcodec as codec  # noqa: E402
import sgcommon as sg  # noqa: E402

DEFAULT_AB = ("upright_piano_c4", "nylon_guitar_g3", "tenor_sax_d4")
RELEASE_S = 0.03


def voice(zone: dict, pcm: list[int], key: int, seconds: float, out_rate: int,
          decay: bool) -> np.ndarray:
    """One note: `seconds` of a zone at `key`, then a short release."""
    ratio = 2.0 ** ((key - zone["root_key"]) / 12.0)
    step = int(round(zone["rate_q16"] * ratio / out_rate))     # Q16 source samples per frame
    frames = int(round((seconds + RELEASE_S) * out_rate))
    loop_start = None if zone["loop_block"] is None else zone["loop_block"] * 16
    y = codec.render(pcm, loop_start, step, frames).astype(np.float64)
    if decay and loop_start is not None and zone["decay_cb_s"] > 0:
        # die away from the moment the loop is reached, at the zone's rate
        t = np.arange(frames) / out_rate - (loop_start * 65536.0 / step) / out_rate
        y *= 10.0 ** (-(zone["decay_cb_s"] / 10.0) * np.maximum(t, 0.0) / 20.0)
    n_rel = int(RELEASE_S * out_rate)
    y[-n_rel:] *= np.linspace(1.0, 0.0, n_rel)
    return y


def zone_for(zones: list[dict], key: int) -> dict:
    for z in zones:
        if z["key_lo"] <= key <= z["key_hi"]:
            return z
    return zones[0] if key < zones[0]["key_lo"] else zones[-1]


def to_int16(y: np.ndarray) -> np.ndarray:
    return np.clip(np.round(y), -32768, 32767).astype(np.int16)


def gap(seconds: float, out_rate: int) -> np.ndarray:
    return np.zeros(int(seconds * out_rate))


def render_instrument(ins: dict, zones: list[dict], decoded: dict, out: Path, out_rate: int,
                      name: str) -> list[str]:
    made = []
    if ins["kind"] == "kit":
        parts = []
        for z in zones:
            length = z["blocks"] * 16 / (z["rate_q16"] / 65536.0)
            parts += [voice(z, decoded[z["id"]], z["root_key"], length, out_rate, False),
                      gap(0.25, out_rate)]
        au.write_wav16(out / f"{name}_hits.wav", to_int16(np.concatenate(parts)), out_rate)
        return [f"{name}_hits.wav"]

    lo = max(zones[0]["key_lo"], zones[0]["root_key"] - 3)
    hi = min(zones[-1]["key_hi"], zones[-1]["root_key"] + 3)
    parts = []
    for key in range(lo, hi + 1):
        z = zone_for(zones, key)
        parts += [voice(z, decoded[z["id"]], key, 0.30, out_rate, True), gap(0.02, out_rate)]
    au.write_wav16(out / f"{name}_chromatic.wav", to_int16(np.concatenate(parts)), out_rate)
    made.append(f"{name}_chromatic.wav")

    parts = []
    for z in zones:
        if z["loop_block"] is None:
            continue
        parts += [voice(z, decoded[z["id"]], z["root_key"], 6.0, out_rate, False), gap(0.5, out_rate)]
    if parts:
        au.write_wav16(out / f"{name}_held.wav", to_int16(np.concatenate(parts)), out_rate)
        made.append(f"{name}_held.wav")
    return made


def render_ab(zone: dict, pcm: list[int], row: dict, recipe_zone: dict, cache: Path, out: Path,
              out_rate: int) -> str:
    import process  # needs what process.py needs

    p = process.params(recipe_zone)
    path = sg.original_path(cache, row["source_id"], row["sha256_original"])
    if path is None or sg.sha256_file(path) != row["sha256_original"]:
        raise RuntimeError(f"{zone['id']}: the cached original does not match the manifest")
    frames, in_rate, _ = au.read_audio(path)
    x = au.to_mono(frames, p["channel"])
    x = au.highpass(x, in_rate, p["hp"])
    onset = au.find_onset(x, in_rate, p["onset_db"], p["preroll_ms"]) + int(round(p["skip"] * in_rate))
    seconds = 3.0
    step = in_rate / out_rate
    orig = au.kaiser_sinc_resample(x, float(onset), step, int(seconds * out_rate),
                                   0.5 * min(1.0, 1.0 / step) * 0.95)
    n_rel = int(RELEASE_S * out_rate)
    orig[-n_rel:] *= np.linspace(1.0, 0.0, n_rel)
    ours = voice(zone, pcm, zone["root_key"], seconds, out_rate, True)
    orig *= np.max(np.abs(ours[: out_rate // 2])) / max(np.max(np.abs(orig[: out_rate // 2])), 1e-9)
    name = f"ab_{zone['id']}.wav"
    au.write_wav16(out / name, to_int16(np.concatenate((orig, gap(0.5, out_rate), ours))), out_rate)
    return name


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--out", type=Path, default=sg.ROOT / "build" / "listen" / "sampler-tooling")
    ap.add_argument("--root", type=Path, default=sg.ROOT)
    ap.add_argument("--rate", type=int, default=48000)
    ap.add_argument("--only", nargs="+")
    ap.add_argument("--ab", nargs="*", help="zones to compare (default: " + ", ".join(DEFAULT_AB)
                    + ", as far as the cache has their originals)")
    ap.add_argument("--cache", type=Path, default=sg.default_cache())
    args = ap.parse_args()

    bank = sgbank.read_bank(args.root / sg.DATA_DIR)
    man = sg.read_json(args.root / sg.MANIFEST_JSON)
    rows = {r["id"]: r for r in man["samples"]}
    decoded = {zid: codec.decode(data)[0] for zid, data in bank["arrays"].items()}
    args.out.mkdir(parents=True, exist_ok=True)

    made = []
    for ins, mi in zip(bank["instruments"], man["instruments"]):
        if args.only and mi["id"] not in args.only:
            continue
        zones = bank["zones"][ins["first_zone"]: ins["first_zone"] + ins["zone_count"]]
        made += render_instrument(ins, zones, decoded, args.out, args.rate, mi["id"])

    ab = DEFAULT_AB if args.ab is None else args.ab
    if ab and not args.only:
        if not args.cache.is_dir():
            print(f"no cache at {args.cache}: the A/B files are left out")
        else:
            recipe = sg.load_recipe(args.root / sg.RECIPE_FILE)
            by_id = {z["id"]: z for ins in recipe["instruments"] for z in ins["zones"]}
            zones = {z["id"]: z for z in bank["zones"]}
            for zid in ab:
                if zid not in zones:
                    print(f"{zid}: no such zone")
                    return 1
                if args.ab is None and sg.original_path(args.cache, rows[zid]["source_id"],
                                                        rows[zid]["sha256_original"]) is None:
                    print(f"{zid}: its original is not in the cache, the A/B file is left out")
                    continue
                made.append(render_ab(zones[zid], decoded[zid], rows[zid], by_id[zid],
                                      args.cache, args.out, args.rate))
    for name in made:
        print(args.out / name)
    print(f"{len(made)} files at {args.rate} Hz")
    return 0


if __name__ == "__main__":
    sys.exit(main())
