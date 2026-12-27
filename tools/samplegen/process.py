#!/usr/bin/env python3
"""Turn cached originals into the shipped sample data, the manifest and the notices.

For each zone of the recipe: read the original (its hash must match the fetch log),
pick a channel, high-pass, find the onset, find a loop and tune the resampling so the
loop is a whole number of 16-sample blocks holding a whole number of periods,
resample, optional treble lift, level the loop and crossfade it, normalise, encode,
decode again and measure.

Writes (under --out-root, the repository by default):
  core/src/samples/sc_smp_bank.h, sc_smp_bank.c, sc_smp_data.h, sc_smp_check.h,
                   sc_smp_<instrument>.c
  third_party/samples/manifest.json, MANIFEST.md, CREDITS.md, licenses/<source>/...
and, in the cache only, shipped-originals.json (which original, by name, each zone is).

No network access. A source is processed only if its fetch log says the licence gate
passed and it is not held. Held sources can be built for listening with --allow-held,
which refuses to write into the repository.

Usage:
  process.py                       build everything from the cache
  process.py --measure             build and report, write nothing
  process.py --only ZONE_OR_INSTRUMENT ...   measure some zones, write nothing
  process.py --check               build in memory and compare with what is committed
"""

from __future__ import annotations

import argparse
import json
import math
import os
import shutil
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np

# Run with "python -I": isolated mode leaves this folder off the path, so add it.
sys.path.insert(0, str(Path(__file__).resolve().parent))

import sgaudio as au  # noqa: E402
import sgcodec as codec  # noqa: E402
import sgcommon as sg  # noqa: E402
import sgcredits  # noqa: E402

DEFAULTS = {
    "channel": "left",      # left, right or mix
    "hp": 30.0,             # high-pass, Hz
    "onset_db": -40.0,      # onset threshold below the peak
    "preroll_ms": 1.0,      # kept before the onset
    "skip": 0.0,            # extra seconds dropped after the onset
    "rate": 16000,          # wanted sample rate, 16000..32000
    "bandwidth": 0.92,      # resampler cutoff as a part of the lower Nyquist
    "preemph": 0.0,         # treble lift, 0..0.5
    "peak": 0.89,           # normalised peak
    "loop_at": 0.5,         # loop start, seconds after the onset
    "loop_len": 0.15,       # wanted loop length, seconds
    "loop_tol": 0.2,        # the length may differ from loop_len by this part
    "xfade": 0.05,          # crossfade at the loop end, seconds
    "xfade_curve": "linear",  # linear (ends alike), power (noise-like), matched (by likeness)
    "loop_spread": 0.04,    # loop starts are tried this far either side of loop_at
    "loop_steps": 9,
    "quiet_start": True,    # slide the loop start to a quiet 16 samples
    "pitch_window": 0.8,    # semitones either side of the root searched for the pitch
    "tune_by": "loop",      # loop: the loop's own pitch; pitch: over a few periods; mean: across the loop
    "pitch_octave": 0,      # octave from the root at which the period is measured
    "loop_periods": "whole",  # whole: loop lengths near a whole number of periods; free: any
    "len": 0.5,             # one-shot length, seconds
    "fade": 0.05,           # one-shot fade-out, seconds
    "tune_cents": 0.0,      # the original is this far from its key, by ear or by a tuner; taken up in the rate
}

# Bounds verify.py holds every shipped zone to.
MIN_SNR_DB = 15.0
MAX_SEAM = 4.0


class ZoneError(Exception):
    pass


def params(z: dict) -> dict:
    p = dict(DEFAULTS)
    p.update(z)
    if not 16000 <= p["rate"] <= 32000:
        raise ZoneError(f"{z['id']}: rate {p['rate']} is outside 16000..32000")
    return p


def snr_db(target: np.ndarray, got: np.ndarray) -> float:
    t = target.astype(np.float64)
    e = got.astype(np.float64) - t
    num = float(np.sum(t * t))
    den = float(np.sum(e * e))
    if den <= 0:
        return 99.0
    return 10.0 * math.log10(max(num, 1e-9) / den)


def build_zone(z: dict, cache: Path, logs: dict) -> dict:
    p = params(z)
    zid = p["id"]
    src_id = p["source"]
    log = logs[src_id]
    rec = log.get("files", {}).get(p["orig"])
    path = cache / src_id / "files" / sg.safe_relpath(rec["path"]) if rec else None
    if rec is None or not path.exists():
        raise ZoneError(f"{zid}: original {p['orig'][:16]} is not in the cache (run fetch.py)")
    sha_orig = sg.sha256_file(path)
    if sha_orig != p["orig"]:
        raise ZoneError(f"{zid}: the cached original does not have the hash the recipe asks for")

    frames, in_rate, fmt = au.read_audio(path)
    x = au.to_mono(frames, p["channel"])
    x = au.highpass(x, in_rate, p["hp"])
    onset = au.find_onset(x, in_rate, p["onset_db"], p["preroll_ms"]) + int(round(p["skip"] * in_rate))
    kind = p["kind"]
    steps = [f"{fmt} {in_rate} Hz {frames.shape[1]}ch",
             f"channel {p['channel']}" if frames.shape[1] > 1 else "mono",
             f"high-pass {p['hp']:g} Hz",
             f"start at {onset / in_rate:.4f} s"]
    out: dict = {"id": zid, "kind": kind, "source": src_id,
                 "sha256_original": sha_orig, "original_size": path.stat().st_size,
                 "original_path": rec["path"], "original_url": rec["url"],
                 "date_downloaded": rec["date"], "flags": []}

    if kind in ("sustain", "decay"):
        root = int(p["root"])
        f_nom = sg.note_hz(root)
        win = float(p["pitch_window"])
        at = onset + int(round(p["loop_at"] * in_rate))
        # pitch_octave: the octave, relative to the root, where the period is looked for
        # (an instrument sounding two reeds an octave apart repeats at the lower one).
        octave = 2.0 ** int(p["pitch_octave"])
        hz, strength = au.detect_pitch(x, in_rate, at, f_nom * octave * 2 ** (-win / 12),
                                       f_nom * octave * 2 ** (win / 12))
        hz /= octave
        if strength < 0.5 or hz <= 0:
            out["flags"].append(f"pitch not found (r={strength:.2f}); nominal pitch used")
            hz = f_nom
        max_lag = int(p["loop_len"] * (1.0 + p["loop_tol"]) * in_rate)
        if p["tune_by"] == "pitch":
            max_lag = min(max_lag, int(4.2 * in_rate / hz) + 4)
        period = au.refine_period(x, at, in_rate / (hz * octave), max_lag) * octave
        try:
            loop = au.find_loop(x, in_rate, onset, p["loop_at"], p["loop_len"], p["xfade"],
                                p["loop_spread"], int(p["loop_steps"]), p["loop_tol"],
                                period if p["loop_periods"] == "whole" else 0.0)
        except ValueError as e:
            raise ZoneError(f"{zid}: {e}") from e
        T = loop["length"]
        periods = max(1, int(round(T / period)))
        period_err = T / period - periods
        hz_loop = periods * in_rate / T
        k = max(1, int(round(T * p["rate"] / in_rate / 16.0)))
        L = 16 * k
        r = L / T
        s = loop["start"]
        if p["quiet_start"]:
            s = au.quiet_start(x, s, in_rate / hz, int(math.ceil(16.0 / r)))
        j = int(math.ceil((s - onset) * r / 16.0))
        t0 = s - 16.0 * j / r
        n = 16 * (j + k)
        cutoff = 0.5 * min(1.0, r) * p["bandwidth"]
        y = au.kaiser_sinc_resample(x, t0, 1.0 / r, n, cutoff)
        y = au.preemphasis(y, p["preemph"])
        ls = 16 * j
        g = min(2.5, max(0.7, loop["level_ratio"]))
        if kind == "sustain":
            g = min(1.25, max(0.8, g))
        m = np.arange(n - ls, dtype=np.float64)
        pre = y.copy()
        y[ls:] *= g ** (m / L)
        xf = min(int(round(p["xfade"] * in_rate * r)), ls)
        if xf > 0:
            i = np.arange(xf, dtype=np.float64)
            w = (i + 1.0) / xf
            dst = n - xf + np.arange(xf)
            src = pre[dst - L] * g ** ((dst - L - ls) / L)
            if p["xfade_curve"] == "power":
                y[dst] = np.sqrt(1.0 - w) * y[dst] + np.sqrt(w) * src
            elif p["xfade_curve"] == "matched":
                # Two ends that are alike by `rho` only: a straight blend would dip, an
                # equal-power one would swell. Scale the blend so the level stays put.
                rho = min(1.0, max(0.0, loop["match"]))
                norm = np.sqrt((1.0 - w) ** 2 + w ** 2 + 2.0 * (1.0 - w) * w * rho)
                y[dst] = ((1.0 - w) * y[dst] + w * src) / norm
            else:
                y[dst] = (1.0 - w) * y[dst] + w * src
        hz_short = in_rate / period
        loop_offset = 1200.0 * math.log2(hz_loop / hz_short)
        hz_mean = spread_c = 0.0
        if p["tune_by"] == "mean":
            # Vibrato, or many players: the pitch moves, and what the ear takes for the
            # note is its mean across the loop.
            hz_mean, spread_c, used = au.mean_pitch(x, in_rate, s, T, f_nom * 2 ** (-win / 12),
                                                    f_nom * 2 ** (win / 12))
            if hz_mean <= 0:
                raise ZoneError(f"{zid}: no steady pitch across the loop ({used} readings)")
            root_rate = in_rate * r * f_nom / hz_mean
            cents = 1200.0 * math.log2(hz_mean / f_nom)
            hz_loop = hz_mean
        elif p["tune_by"] == "pitch":
            # Tune by the pitch measured over a few periods at the loop point. For
            # strings whose partials run sharp the loop's own pitch is not the note's.
            root_rate = in_rate * r * f_nom / hz_short
            cents = 1200.0 * math.log2(hz_short / f_nom)
        else:
            root_rate = f_nom * L / periods
            cents = 1200.0 * math.log2(hz_loop / f_nom)
        decay = au.decay_rate(x, in_rate, s) if kind == "decay" else 0.0
        out.update({"root": root, "loop_block": j, "loop_start": ls, "loop_len": L,
                    "periods": periods, "root_rate": root_rate,
                    "loop_match": loop["match"], "level_ratio": loop["level_ratio"],
                    "tuned_cents": cents, "period_error": period_err,
                    "loop_pitch_offset_cents": loop_offset if p["tune_by"] == "pitch" else 0.0,
                    "pitch_strength": strength, "decay_db_s": max(0.0, decay)})
        steps += [f"pitch {hz_loop:.3f} Hz ({cents:+.1f} cents from key {root})",
                  f"loop of {periods} periods found at {s / in_rate:.4f} s, {T:.3f} input samples "
                  f"(match {loop['match']:.4f})",
                  f"resample x{r:.6f} (Kaiser sinc, cutoff {cutoff * in_rate:.0f} Hz) so the loop is "
                  f"{L} samples; plays at key {root} at {root_rate:.3f} Hz",
                  f"loop levelled by {au.db(g):+.2f} dB over its length"
                  + (f"; the original dies away at {decay:.1f} dB/s there" if kind == "decay" else ""),
                  f"{p['xfade_curve']} crossfade of {xf} samples into the loop end"]
        if p["tune_by"] == "mean":
            steps.append(f"tuned by the mean pitch across the loop, which moves over {spread_c:.0f} cents")
        if p["tune_by"] == "pitch":
            steps.append(f"tuned by the pitch at the loop point, {hz_short:.3f} Hz; "
                         f"the loop itself sits {loop_offset:+.1f} cents from it")
            if abs(loop_offset) > 8:
                out["flags"].append(f"loop pitch {loop_offset:+.0f} cents from the note's")
        if abs(cents) > 35:
            out["flags"].append(f"tuned by {cents:+.0f} cents: check the root key")
        if abs(period_err) > 0.2 and p["tune_by"] == "loop":
            out["flags"].append(f"loop is {period_err:+.2f} periods off a whole number")
        out["xfade_curve"] = p["xfade_curve"]
        if loop["match"] < 0.9 and p["xfade_curve"] == "matched":
            out["flags"].append(f"ensemble loop, ends alike by {loop['match']:.2f}: the loop is a repeated slice")
        elif loop["match"] < 0.9:
            out["flags"].append(f"loop match {loop['match']:.2f}: the two ends differ")
        if kind == "sustain" and not 0.8 <= loop["level_ratio"] <= 1.25:
            out["flags"].append(f"level changes by {au.db(loop['level_ratio']):+.1f} dB across the loop")
    elif kind == "oneshot":
        r = p["rate"] / in_rate
        avail = (len(x) - onset) / in_rate
        length = min(float(p["len"]), avail)
        n = 16 * int(math.ceil(length * p["rate"] / 16.0))
        cutoff = 0.5 * min(1.0, r) * p["bandwidth"]
        y = au.kaiser_sinc_resample(x, float(onset), 1.0 / r, n, cutoff)
        y = au.preemphasis(y, p["preemph"])
        nf = min(n, int(round(p["fade"] * p["rate"])))
        if nf > 0:
            i = np.arange(nf, dtype=np.float64)
            y[n - nf:] *= 0.5 * (1.0 + np.cos(math.pi * (i + 1.0) / nf))
        root = int(p.get("root", 60))
        root_rate = float(p["rate"])
        if p.get("tune"):
            f_nom = sg.note_hz(root)
            win = float(p["pitch_window"])
            hz, strength = au.detect_pitch(x, in_rate, onset + int(round(p.get("tune_at", 0.05) * in_rate)),
                                           f_nom * 2 ** (-win / 12), f_nom * 2 ** (win / 12),
                                           float(p.get("tune_span", 0.0)))
            if strength < 0.5 or hz <= 0:
                out["flags"].append(f"pitch not found (r={strength:.2f}); nominal pitch used")
            else:
                root_rate *= f_nom / hz
                steps.append(f"pitch {hz:.3f} Hz ({1200.0 * math.log2(hz / f_nom):+.1f} cents from key {root}), "
                             f"taken up in the rate")
        out.update({"root": root, "loop_block": None, "loop_start": None, "loop_len": 0,
                    "periods": 0, "root_rate": root_rate, "decay_db_s": 0.0})
        steps += [f"resample x{r:.6f} (Kaiser sinc, cutoff {cutoff * in_rate:.0f} Hz) to {p['rate']} Hz",
                  f"length {n} samples, fade-out {nf} samples"]
    else:
        raise ZoneError(f"{zid}: kind {kind!r}")

    if p["tune_cents"]:
        out["root_rate"] *= 2.0 ** (-float(p["tune_cents"]) / 1200.0)
        steps.append(f"{p['tune_cents']:+g} cents from its key, taken up in the rate")
    if p["preemph"] > 0:
        steps.append(f"treble lift {p['preemph']:g}")
    peak = float(np.max(np.abs(y)))
    if peak <= 0:
        raise ZoneError(f"{zid}: silent")
    gain = p["peak"] / peak
    pcm = np.clip(np.floor(y * gain * 32768.0 + 0.5), -32768, 32767).astype(np.int64)
    steps.append(f"gain {au.db(gain):+.2f} dB to a peak of {p['peak']:g}")
    data = codec.encode(pcm, out["loop_block"])
    dec, loops = codec.decode(data)
    dec = np.asarray(dec, dtype=np.int64)
    steps.append("4-bit block encode, 16-bit rounding")
    out.update({
        "data": data, "pcm": pcm, "decoded": dec, "samples": len(pcm),
        "blocks": len(pcm) // 16, "bytes": len(data), "sha256_shipped": sg.sha256_bytes(data),
        "snr_db": snr_db(pcm, dec),
        "peak_error": int(np.max(np.abs(dec - pcm))),
        "decoded_peak": int(np.max(np.abs(dec))),
        "processing": "; ".join(steps),
        "rate_wanted": p["rate"],
    })
    if out["loop_block"] is not None:
        ls = out["loop_start"]
        out["loop_exact"] = codec.loop_is_exact(data, out["loop_block"]) and loops
        out["loop_snr_db"] = snr_db(pcm[ls:], dec[ls:])
        out["first_loop_block_snr_db"] = snr_db(pcm[ls: ls + 16], dec[ls: ls + 16])
        out["seam_step_target"], out["seam_kink_target"] = codec.seam_measures(pcm, ls)
        out["seam_step"], out["seam_kink"] = codec.seam_measures(dec, ls)
        loop_rms = math.sqrt(float(np.mean(pcm[ls:].astype(np.float64) ** 2)))
        e0 = (dec[ls: ls + 16] - pcm[ls: ls + 16]).astype(np.float64)
        out["first_loop_block_error_db"] = au.db(math.sqrt(float(np.mean(e0 * e0))) / max(loop_rms, 1.0))
        if not out["loop_exact"]:
            out["flags"].append("LOOP NOT EXACT")
        if max(out["seam_step_target"], out["seam_kink_target"], out["seam_step"]) > MAX_SEAM:
            out["flags"].append(f"seam: step {out['seam_step_target']:.1f}x, kink "
                                f"{out['seam_kink_target']:.1f}x the loop's own before coding, "
                                f"step {out['seam_step']:.1f}x after")
        if out["loop_snr_db"] < 20:
            out["flags"].append(f"loop SNR {out['loop_snr_db']:.1f} dB")
    if out["snr_db"] < 20:
        out["flags"].append(f"SNR {out['snr_db']:.1f} dB")
    return out


def assign_keys(ins: dict, built: list[dict]) -> None:
    """Key range of each zone: split halfway between neighbouring roots."""
    if ins["kind"] == "kit":
        for i, b in enumerate(built):
            b["key_lo"] = b["key_hi"] = i
        return
    order = sorted(built, key=lambda b: b["root"])
    lo, hi = ins["range"] if ins.get("range") else (0, 127)
    for i, b in enumerate(order):
        b["key_lo"] = lo if i == 0 else (order[i - 1]["root"] + b["root"]) // 2 + 1
        b["key_hi"] = hi if i == len(order) - 1 else (b["root"] + order[i + 1]["root"]) // 2
    built.sort(key=lambda b: b["root"])


def add_hints(ins: dict, built: list[dict]) -> None:
    """Two helps for the engine. level_db evens out the loudness inside an instrument: every
    zone has the same peak, so a spiky note is softer than a round one. decay_use_db_s
    smooths the measured dying rates along the keyboard (a beating string can measure nothing
    or double): the line through them with the middle slope of all pairs, never slower
    towards the top."""
    levels = []
    for b in built:
        y = b["pcm"].astype(np.float64) / 32768.0
        n = max(256, int(0.35 * b["root_rate"]))
        env = np.sqrt(np.convolve(y[:n] ** 2, np.ones(64) / 64, "same"))
        levels.append(20.0 * math.log10(math.sqrt(float(np.mean(env[env > env.max() * 0.1] ** 2)))))
        b["decay_use_db_s"] = b["decay_db_s"]
    mid = float(np.median(levels))
    for b, level in zip(built, levels):
        b["level_db"] = 0.0 if ins["kind"] == "kit" else max(-6.0, min(6.0, mid - level))
    if ins["kind"] == "decay" and len(built) >= 4:
        k = np.array([b["root"] for b in built], dtype=np.float64)
        d = np.log(np.maximum(1.5, [b["decay_db_s"] for b in built]))
        slope = max(0.0, float(np.median([(d[j] - d[i]) / (k[j] - k[i])
                                          for i in range(len(k)) for j in range(i + 1, len(k))])))
        base = float(np.median(d - slope * k))
        for b in built:
            b["decay_use_db_s"] = math.exp(slope * b["root"] + base)


# ---------------------------------------------------------------- C output

HEADER_NOTE = "/* Generated by tools/samplegen/process.py. Do not edit by hand. */\n"


def c_bank_header(instruments: list, zones: list, total: int, credit_count: int) -> str:
    lines = [HEADER_NOTE,
             "#ifndef SC_SMP_BANK_H\n#define SC_SMP_BANK_H\n\n#include <stdint.h>\n\n",
             "/* The 16-bit sampler's sample bank. tools/samplegen/FORMAT.md is the format's\n"
             " * specification; third_party/samples/ holds where every sample came from.\n"
             " *\n"
             " * A zone's data is `blocks` blocks of 9 bytes, 16 samples each. A looped zone\n"
             " * plays to its end and continues at block `loop_block`; a one-shot ends. */\n\n",
             "#define SC_SMP_BLOCK_BYTES 9\n#define SC_SMP_BLOCK_SAMPLES 16\n"
             "#define SC_SMP_NO_LOOP 0xFFFFFFFFu\n"
             f"#define SC_SMP_DATA_BYTES {total}u\n"
             f"#define SC_SMP_KERNEL_SHIFT {codec.KERNEL_SHIFT}\n\n",
             "enum { SC_SMP_SUSTAIN = 0, SC_SMP_DECAY = 1, SC_SMP_KIT = 2, SC_SMP_ONESHOT = 3 };\n\n",
             "/* What an instrument's samples ask of whoever passes them on.\n"
             " * NONE: public domain, nothing asked. COURTESY: public domain, the maker asks for\n"
             " * credit; it is given in the credits file and has no string here. REQUIRED: an\n"
             " * attribution licence; the credit must travel with the sound, and has a string. */\n"
             "enum { SC_SMP_CREDIT_NONE = 0, SC_SMP_CREDIT_COURTESY = 1, SC_SMP_CREDIT_REQUIRED = 2 };\n"
             "#define SC_SMP_NO_CREDIT 0xFFu\n"
             f"#define SC_SMP_CREDIT_COUNT {max(1, credit_count)}\n\n",
             "typedef struct sc_smp_zone {\n"
             "    const uint8_t *data;   /* blocks * 9 bytes */\n"
             "    uint32_t blocks;\n"
             "    uint32_t loop_block;   /* first block of the loop, or SC_SMP_NO_LOOP */\n"
             "    uint32_t rate_q16;     /* Hz * 65536: the rate at which the data sounds at root_key */\n"
             "    uint8_t  root_key;     /* MIDI key */\n"
             "    uint8_t  key_lo;       /* keys served; in a kit both are the hit's index */\n"
             "    uint8_t  key_hi;\n"
             "    uint8_t  pad;\n"
             "    int16_t  decay_cb_s;   /* how fast the note dies from the loop on, 0.1 dB/s; 0 = held */\n"
             "    int16_t  level_cb;     /* what to add so the zones of an instrument are equally loud, 0.1 dB */\n"
             "} sc_smp_zone;\n\n",
             "typedef struct sc_smp_instrument {\n"
             "    const char *name;\n"
             "    uint16_t first_zone;   /* index into sc_smp_zones, zones in rising key order */\n"
             "    uint8_t  zone_count;\n"
             "    uint8_t  kind;         /* SC_SMP_SUSTAIN, _DECAY, _KIT or _ONESHOT */\n"
             "    uint8_t  credit;       /* SC_SMP_CREDIT_NONE, _COURTESY or _REQUIRED */\n"
             "    uint8_t  credit_index; /* index into sc_smp_credits when credit is REQUIRED,\n"
             "                            * SC_SMP_NO_CREDIT otherwise */\n"
             "    uint8_t  pad[2];\n"
             "} sc_smp_instrument;\n\n",
             "typedef enum {\n"]
    for ins in instruments:
        lines.append(f"    SC_SMP_I_{ins['id'].upper()},\n")
    lines.append("    SC_SMP_INSTRUMENT_COUNT\n} sc_smp_instrument_id;\n\ntypedef enum {\n")
    for z in zones:
        lines.append(f"    SC_SMP_Z_{z['id'].upper()},\n")
    lines.append("    SC_SMP_ZONE_COUNT\n} sc_smp_zone_id;\n\n")
    lines.append("extern const sc_smp_zone sc_smp_zones[SC_SMP_ZONE_COUNT];\n"
                 "extern const sc_smp_instrument sc_smp_instruments[SC_SMP_INSTRUMENT_COUNT];\n\n"
                 "/* Credit lines, one per source whose licence requires credit: the creator, the\n"
                 " * licence, and the name of the file with the full credit (third_party/samples/\n"
                 " * CREDITS.md, which ships with the app). Only an instrument with credit ==\n"
                 " * SC_SMP_CREDIT_REQUIRED points at a line. A credit by courtesy is in that file\n"
                 " * alone. */\n"
                 "extern const char *const sc_smp_credits[SC_SMP_CREDIT_COUNT];\n\n"
                 "/* Interpolation weights at a distance of j/256 samples, j = 0..512. */\n"
                 "extern const int16_t sc_smp_kernel[513];\n\n"
                 "#endif /* SC_SMP_BANK_H */\n")
    return "".join(lines)


def c_data_header(zones: list) -> str:
    lines = [HEADER_NOTE, "#ifndef SC_SMP_DATA_H\n#define SC_SMP_DATA_H\n\n#include <stdint.h>\n\n"]
    for z in zones:
        lines.append(f"extern const uint8_t sc_smp_d_{z['id']}[{z['bytes']}];\n")
    lines.append("\n#endif /* SC_SMP_DATA_H */\n")
    return "".join(lines)


def c_data_file(ins: dict, built: list) -> str:
    lines = [HEADER_NOTE, f"/* {ins['name']}: {len(built)} zones, "
             f"{sum(b['bytes'] for b in built)} bytes. One block of 9 bytes per line. */\n",
             '#include "sc_smp_data.h"\n']
    for b in built:
        lines.append(f"\nconst uint8_t sc_smp_d_{b['id']}[{b['bytes']}] = {{\n")
        d = b["data"]
        for o in range(0, len(d), 9):
            lines.append(",".join(str(v) for v in d[o: o + 9]) + ",\n")
        lines.append("};\n")
    return "".join(lines)


CREDIT_ENUM = {"none": "SC_SMP_CREDIT_NONE", "courtesy": "SC_SMP_CREDIT_COURTESY",
               "required": "SC_SMP_CREDIT_REQUIRED"}


def c_bank_source(instruments: list, per_ins: list, zones: list, sources: dict, strings: list) -> str:
    kinds = {"sustain": "SC_SMP_SUSTAIN", "decay": "SC_SMP_DECAY", "kit": "SC_SMP_KIT",
             "oneshot": "SC_SMP_ONESHOT"}
    lines = [HEADER_NOTE, '#include "sc_smp_bank.h"\n#include "sc_smp_data.h"\n\n',
             "const sc_smp_zone sc_smp_zones[SC_SMP_ZONE_COUNT] = {\n"]
    for z in zones:
        loop = "SC_SMP_NO_LOOP" if z["loop_block"] is None else f"{z['loop_block']}u"
        lines.append(f"    {{ sc_smp_d_{z['id']}, {z['blocks']}u, {loop}, {rate_q16(z)}u, "
                     f"{z['root']}, {z['key_lo']}, {z['key_hi']}, 0, {decay_cb(z)}, {level_cb(z)} }},\n")
    lines.append("};\n\nconst sc_smp_instrument sc_smp_instruments[SC_SMP_INSTRUMENT_COUNT] = {\n")
    first = 0
    for ins, built in zip(instruments, per_ins):
        credit = sources[ins["source"]]["credit"]
        index = str(strings.index(ins["source"])) if credit == "required" else "SC_SMP_NO_CREDIT"
        lines.append(f"    {{ \"{ins['name']}\", {first}, {len(built)}, {kinds[ins['kind']]}, "
                     f"{CREDIT_ENUM[credit]}, {index}, {{ 0, 0 }} }},\n")
        first += len(built)
    lines.append("};\n\nconst int16_t sc_smp_kernel[513] = {\n")
    k = codec.KERNEL
    for o in range(0, 513, 12):
        lines.append("    " + ", ".join(str(v) for v in k[o: o + 12]) + ",\n")
    lines.append("};\n")
    return "".join(lines)


CHECK_FRAMES = 2048
CHECK_STEP_Q16 = 107479     # about 1.64 samples per frame: every phase gets used


def check_hashes(z: dict) -> tuple[int, int]:
    """What a correct decoder gets for a zone: a hash of its decoded samples and a
    hash of a short interpolated render from the start."""
    pcm, _ = codec.decode(z["data"])
    ls = None if z["loop_block"] is None else z["loop_block"] * 16
    render = codec.render(pcm, ls, CHECK_STEP_Q16, CHECK_FRAMES)
    return codec.fnv1a64(pcm), codec.fnv1a64(int(v) for v in render)


def c_check_header(zones: list) -> str:
    hashes = [check_hashes(z) for z in zones]
    lines = [HEADER_NOTE, "#ifndef SC_SMP_CHECK_H\n#define SC_SMP_CHECK_H\n\n#include <stdint.h>\n\n"
             "#include \"sc_smp_bank.h\"\n\n",
             "/* What a correct decoder gets, for tests (tools/samplegen/FORMAT.md, section 10).\n"
             " * Each hash is FNV-1a, 64-bit, over 16-bit values, low byte first.\n"
             " * decoded: every sample of the zone, from history 0.\n"
             " * render:  SC_SMP_CHECK_FRAMES frames from position 0 at a step of\n"
             " *          SC_SMP_CHECK_STEP_Q16 / 65536 samples, with the interpolation. */\n\n",
             f"#define SC_SMP_CHECK_FRAMES {CHECK_FRAMES}\n",
             f"#define SC_SMP_CHECK_STEP_Q16 {CHECK_STEP_Q16}\n\n",
             "static const uint64_t sc_smp_check_decoded[SC_SMP_ZONE_COUNT] = {\n"]
    lines += [f"    0x{h[0]:016x}ull, /* {z['id']} */\n" for h, z in zip(hashes, zones)]
    lines.append("};\n\nstatic const uint64_t sc_smp_check_render[SC_SMP_ZONE_COUNT] = {\n")
    lines += [f"    0x{h[1]:016x}ull, /* {z['id']} */\n" for h, z in zip(hashes, zones)]
    lines.append("};\n\n#endif /* SC_SMP_CHECK_H */\n")
    return "".join(lines)


def rate_q16(z: dict) -> int:
    return int(math.floor(z["root_rate"] * 65536.0 + 0.5))


def decay_cb(z: dict) -> int:
    return int(min(32767, math.floor(z["decay_use_db_s"] * 10.0 + 0.5)))


def level_cb(z: dict) -> int:
    return int(math.floor(z["level_db"] * 10.0 + 0.5))


# ---------------------------------------------------------------- manifest

def manifest_rows(instruments, per_ins, sources, logs) -> list:
    rows = []
    for ins, built in zip(instruments, per_ins):
        for b in built:
            src = sources[b["source"]]
            row = {
                "id": b["id"],
                "shipped": f"{sg.DATA_DIR.as_posix()}/sc_smp_{ins['id']}.c: sc_smp_d_{b['id']}",
                "instrument": ins["id"],
                "instrument_name": ins["name"],
                "kind": b["kind"],
                "key_lo": b["key_lo"], "key_hi": b["key_hi"], "root_key": b["root"],
                "rate_hz": round(b["root_rate"], 4),
                "rate_q16": rate_q16(b),
                "samples": b["samples"], "blocks": b["blocks"], "bytes": b["bytes"],
                "loop_start_sample": b["loop_start"],
                "loop_end_sample": b["samples"] if b["loop_block"] is not None else None,
                "loop_block": b["loop_block"],
                "decay_db_per_s": round(b.get("decay_db_s", 0.0), 2),
                "decay_cb_s": decay_cb(b), "level_cb": level_cb(b),
                "source_id": b["source"],
                "source_revision": src["revision"],
                "source_class": src["class"],
                "credit": src["credit"],
                "sha256_original": b["sha256_original"],
                "original_size": b["original_size"],
                "license": src["licence"],
                "license_name": src["licence_name"],
                "license_url": src["licence_url"],
                "license_quote": src["quote"],
                "license_quote_from": src["quote_file"],
                "license_text": "LICENSE" if src["class"] == "own"
                                else f"{sg.LICENCES_DIR.as_posix()}/{b['source']}/",
                "date_downloaded": b["date_downloaded"],
                "sha256_shipped": b["sha256_shipped"],
                "processing": b["processing"],
                "quality": quality(b),
                "notes": "; ".join(b["flags"]),
            }
            rows.append(row)
    return rows


def quality(b: dict) -> dict:
    q = {"snr_db": round(b["snr_db"], 2), "peak_error": b["peak_error"],
         "decoded_peak": b["decoded_peak"]}
    if b["loop_block"] is not None:
        q.update({"loop_exact": b["loop_exact"],
                  "loop_snr_db": round(b["loop_snr_db"], 2),
                  "first_loop_block_snr_db": round(b["first_loop_block_snr_db"], 2),
                  "first_loop_block_error_db": round(b["first_loop_block_error_db"], 2),
                  "seam_step_target": round(b["seam_step_target"], 3),
                  "seam_kink_target": round(b["seam_kink_target"], 3),
                  "seam_step": round(b["seam_step"], 3),
                  "seam_kink": round(b["seam_kink"], 3),
                  "loop_match": round(b["loop_match"], 4),
                  "crossfade": b["xfade_curve"],
                  "level_ratio_db": round(au.db(b["level_ratio"]), 2),
                  "tuned_cents": round(b["tuned_cents"], 2),
                  "period_error": round(b["period_error"], 4),
                  "loop_pitch_offset_cents": round(b["loop_pitch_offset_cents"], 2),
                  "pitch_strength": round(b["pitch_strength"], 3)})
    return q


def manifest_sources(used: list, sources: dict, logs: dict) -> dict:
    out = {}
    for sid in used:
        src, log = sources[sid], logs[sid]
        files = []
        for lf in src["licence_file"]:
            rec = log["licence"].get(lf["save_as"])
            if rec is None:
                continue
            files.append({"name": lf["save_as"], "date": rec["date"],
                          "size": rec["size"], "sha256": rec["sha256"],
                          "shipped": bool(lf.get("ship")),
                          "must_contain": lf.get("require", [])})
        out[sid] = {"what": src["what"], "class": src["class"], "credit": src["credit"],
                    "revision": src["revision"], "license": src["licence"],
                    "license_name": src["licence_name"], "license_url": src["licence_url"],
                    "license_quote": src["quote"], "license_quote_from": src["quote_file"],
                    "license_quote_partial": bool(src.get("quote_partial")),
                    "gate_checked": log["gate"]["checked"], "license_files": files}
        if src["class"] == "own":
            out[sid]["made_of"] = src.get("made_of", [])
    return out


CLASS_WORDS = {"cc0": "public domain (CC0 1.0)", "cc-by-3.0": "attribution (CC BY 3.0)",
               "cc-by-4.0": "attribution (CC BY 4.0)", "own": "of our own"}


def manifest_markdown(man: dict) -> str:
    rows = man["samples"]
    classes = sorted({s["class"] for s in man["sources"].values()})
    lines = ["# Sample manifest\n\n",
             "Generated by `tools/samplegen/process.py` from `manifest.json`, which holds every field.\n"
             "Do not edit by hand.\n\n",
             f"{len(rows)} samples, {man['total_bytes']} bytes, from {len(man['sources'])} sources: "
             + ", ".join(f"{sum(1 for s in man['sources'].values() if s['class'] == c)} {CLASS_WORDS[c]}"
                         for c in classes) + ".\n\n",
             "A source is named here by an id of ours and its pinned revision, an original by its\n"
             "SHA-256 and size. What a source is called and who made it is said by its own readme,\n"
             "kept unmodified in `licenses/<id>/`; `CREDITS.md` gives the credits.\n\n## Sources\n\n",
             "| Source | What it is | Class | Credit | Revision | Licence | Sentence quoted | Texts kept |\n"
             "|---|---|---|---|---|---|---|---|\n"]
    for sid, s in man["sources"].items():
        quote = ("[...] " if s["license_quote_partial"] else "") + s["license_quote"]
        kept = ", ".join(f"`{f['name']}`" for f in s["license_files"] if f["shipped"])
        lines.append(f"| `{sid}` | {s['what']} | {s['class']} | {s['credit']} | `{s['revision']}` | "
                     f"[{s['license_name']}]({s['license_url']}) | \"{quote}\" ({s['license_quote_from']}) | "
                     f"{kept} |\n")
    lines.append("\n## Instruments\n\n| Instrument | Name | Kind | Zones | Bytes | Source | Credit |\n"
                 "|---|---|---|---|---|---|---|\n")
    for i in man["instruments"]:
        lines.append(f"| `{i['id']}` | {i['name']} | {i['kind']} | {len(i['zones'])} | {i['bytes']} | "
                     f"`{i['source']}` | {i['credit']} |\n")
    lines.append("\n## Samples\n\nHashes of the shipped data are shown by their first 16 digits; "
                 "`manifest.json` has them whole.\n")
    lines.append("\n| Sample | Keys | Root | Rate, Hz | Samples | Loop | Bytes | Source | "
                 "SHA-256 of the original | Size of the original | Downloaded | SHA-256 shipped |\n"
                 "|---|---|---|---|---|---|---|---|---|---|---|---|\n")
    for r in rows:
        loop = "-" if r["loop_block"] is None else f"{r['loop_start_sample']}..{r['loop_end_sample']}"
        keys = f"{r['key_lo']}" if r["key_lo"] == r["key_hi"] else f"{r['key_lo']}-{r['key_hi']}"
        lines.append(f"| `{r['id']}` | {keys} | {r['root_key']} | {r['rate_hz']:.2f} | {r['samples']} | {loop} | "
                     f"{r['bytes']} | `{r['source_id']}` | `{r['sha256_original']}` | {r['original_size']} | "
                     f"{r['date_downloaded']} | `{r['sha256_shipped'][:16]}` |\n")
    lines.append(
        "\n## Measured\n\n"
        "SNR: the decoded data against what was encoded, whole zone and loop alone. "
        "Tick: the coding error of the loop's first block (which may not use prediction) against "
        "the level of the loop. Seam: the step and the kink across the loop's wrap before coding, "
        "in units of the loop's own usual step and kink (1 is a seam like any other place). "
        "Match: likeness of the loop's two ends before the crossfade. Tuned: how far the "
        "original was from its key, corrected in the rate. Decay: how fast the original was "
        "dying at the loop.\n\n"
        "| Sample | SNR, dB | Loop SNR, dB | Tick, dB | Seam step | Seam kink | Match | Tuned, cents | "
        "Decay, dB/s | Notes |\n|---|---|---|---|---|---|---|---|---|---|\n")
    for r in rows:
        q = r["quality"]
        if r["loop_block"] is None:
            lines.append(f"| `{r['id']}` | {q['snr_db']:.1f} | - | - | - | - | - | - | - | {r['notes']} |\n")
        else:
            lines.append(f"| `{r['id']}` | {q['snr_db']:.1f} | {q['loop_snr_db']:.1f} | "
                         f"{q['first_loop_block_error_db']:.1f} | {q['seam_step_target']:.2f} | "
                         f"{q['seam_kink_target']:.2f} | {q['loop_match']:.3f} | {q['tuned_cents']:+.1f} | "
                         f"{r['decay_db_per_s']:.1f} | {r['notes']} |\n")
    lines.append("\n## Processing\n\n")
    for r in rows:
        lines.append(f"- `{r['id']}`: {r['processing']}.\n")
    return "".join(lines)


# ---------------------------------------------------------------- driver

def load_logs(cache: Path, sources: dict) -> dict:
    logs = {}
    for sid in sources:
        p = cache / sid / "fetch-log.json"
        if p.exists():
            logs[sid] = sg.read_json(p)
    return logs


def report_line(b: dict) -> str:
    if b["loop_block"] is None:
        return (f"{b['id']:<26} {b['bytes']:6d} B  {b['root_rate']:8.1f} Hz  snr {b['snr_db']:5.1f}"
                f"  {'; '.join(b['flags'])}")
    return (f"{b['id']:<26} {b['bytes']:6d} B  {b['root_rate']:8.1f} Hz  snr {b['snr_db']:5.1f} "
            f"loop {b['loop_snr_db']:5.1f}  "
            f"L {b['loop_len']:5d}/{b['periods']:<4d} match {b['loop_match']:.3f} "
            f"lvl {au.db(b['level_ratio']):+5.1f} tune {b['tuned_cents']:+6.1f}c "
            f"off {b['loop_pitch_offset_cents']:+5.1f} dec {b['decay_db_s']:4.1f} "
            f"seam {b['seam_step_target']:.2f}/{b['seam_kink_target']:.2f}>{b['seam_step']:.2f}/{b['seam_kink']:.2f} "
            f"tick {b['first_loop_block_error_db']:5.1f} "
            f"{'ok' if b['loop_exact'] else 'NOT EXACT'}  {'; '.join(b['flags'])}")


def build_all(recipe: dict, sources: dict, logs: dict, cache: Path, allow_held: bool,
              only: list[str] | None):
    per_ins = []
    instruments = []
    todo = []
    for ins in recipe["instruments"]:
        for z in ins["zones"]:
            if only and z["id"] not in only and ins["id"] not in only:
                continue
            sid = z["source"]
            if sid not in sources:
                raise ZoneError(f"{z['id']}: source {sid!r} is not in the source list")
            if sources[sid].get("held") and not allow_held:
                raise ZoneError(f"{z['id']}: source {sid} is held and may not be used")
            if sources[sid]["class"] not in sg.CLASSES:
                raise ZoneError(f"{z['id']}: source {sid} has a class the rule does not accept")
            if sid not in logs or not logs[sid].get("gate", {}).get("pass"):
                raise ZoneError(f"{z['id']}: source {sid} has not passed the licence gate (run fetch.py)")
            todo.append(z)
    # A zone depends on nothing but its original, so they are built side by side.
    jobs = min(6, max(1, (os.cpu_count() or 2) // 2), len(todo))
    if jobs > 1:
        with ProcessPoolExecutor(jobs) as pool:
            done = list(pool.map(build_zone, todo, [cache] * len(todo),
                                 [{z["source"]: logs[z["source"]]} for z in todo], chunksize=2))
    else:
        done = [build_zone(z, cache, logs) for z in todo]
    by_id = {b["id"]: b for b in done}
    for ins in recipe["instruments"]:
        built = [by_id[z["id"]] for z in ins["zones"] if z["id"] in by_id]
        for b in built:
            print(report_line(b), flush=True)
        if built:
            assign_keys(ins, built)
            if len(built) == len(ins["zones"]):
                add_hints(ins, built)
            per_ins.append(built)
            instruments.append(ins)
    return instruments, per_ins


def outputs(instruments, per_ins, sources, logs, cache: Path, credits: dict) -> dict[str, bytes]:
    """Every generated file as relative path -> bytes."""
    zones = [b for built in per_ins for b in built]
    total = sum(b["bytes"] for b in zones)
    files: dict[str, bytes] = {}
    d = sg.DATA_DIR.as_posix()
    used = []
    for b in zones:
        if b["source"] not in used:
            used.append(b["source"])
    credited = [sid for sid in used if sources[sid]["credit"] != "none"]
    strings = [sid for sid in used if sources[sid]["credit"] == "required"]
    files[f"{d}/sc_smp_bank.h"] = c_bank_header(instruments, zones, total, len(strings)).encode()
    files[f"{d}/sc_smp_data.h"] = c_data_header(zones).encode()
    files[f"{d}/sc_smp_bank.c"] = c_bank_source(instruments, per_ins, zones, sources, strings).encode()
    files[f"{d}/sc_smp_check.h"] = c_check_header(zones).encode()
    for ins, built in zip(instruments, per_ins):
        files[f"{d}/sc_smp_{ins['id']}.c"] = c_data_file(ins, built).encode()
    man = {
        "format": 2,
        "about": "One row per shipped sample. Written by tools/samplegen/process.py; do not edit by hand.",
        "rule": "Only samples that their source itself puts in the public domain (CC0 1.0) or under an "
                "attribution licence that allows commercial use and changes (CC BY 3.0 or 4.0).",
        "naming": "A source is an id of ours and a pinned revision; an original is its SHA-256 and size. "
                  "The source's own readme in licenses/<id>/ says what it is called.",
        "tools": {"kernel_sha256": codec.kernel_sha256(), **au.reader_versions()},
        "total_bytes": total,
        "instruments": [{"id": ins["id"], "name": ins["name"], "kind": ins["kind"],
                         "zones": [b["id"] for b in built],
                         "bytes": sum(b["bytes"] for b in built),
                         "source": ins["source"],
                         "class": sources[ins["source"]]["class"],
                         "credit": sources[ins["source"]]["credit"],
                         "credit_index": strings.index(ins["source"]) if ins["source"] in strings else None}
                        for ins, built in zip(instruments, per_ins)],
        "credited_sources": credited,
        "credit_strings": strings,
        "sources": manifest_sources(used, sources, logs),
        "samples": manifest_rows(instruments, per_ins, sources, logs),
    }
    files[sg.MANIFEST_JSON.as_posix()] = (json.dumps(man, indent=1, ensure_ascii=False) + "\n").encode("utf-8")
    files[sg.MANIFEST_MD.as_posix()] = manifest_markdown(man).encode("utf-8")
    texts: dict[str, dict[str, bytes]] = {}
    for sid in used:
        texts[sid] = {}
        for lf in sources[sid]["licence_file"]:
            if lf.get("ship"):
                src_path = cache / sid / "licence" / sg.safe_relpath(lf["save_as"])
                texts[sid][lf["save_as"]] = src_path.read_bytes()
                files[f"{sg.LICENCES_DIR.as_posix()}/{sid}/{lf['save_as']}"] = texts[sid][lf["save_as"]]
    try:
        files[f"{d}/sc_smp_credits.c"] = sgcredits.c_source(man, credits).encode("ascii")
        files[sg.CREDITS_MD.as_posix()] = sgcredits.markdown(man, credits, texts).encode("utf-8")
    except (ValueError, UnicodeEncodeError) as e:
        raise ZoneError(str(e)) from e
    return files


def private_index(per_ins: list) -> dict:
    """Which original each shipped zone was made from, by name: for the cache only."""
    return {b["id"]: {"source": b["source"], "path": b["original_path"], "url": b["original_url"],
                      "sha256": b["sha256_original"], "size": b["original_size"]}
            for built in per_ins for b in built}


DATED = ("date", "date_downloaded", "gate_checked", "tools")


def without_dates(node):
    """A manifest without the fields that depend on the day of the download or on the
    versions of the libraries: a cache filled on another day is still the same data."""
    if isinstance(node, dict):
        return {k: without_dates(v) for k, v in node.items() if k not in DATED}
    if isinstance(node, list):
        return [without_dates(v) for v in node]
    return node


def check_against(files: dict[str, bytes], root: Path) -> int:
    """Compare a fresh build with the files under `root`. Data, tables and licence
    texts must match byte for byte; the manifest must match apart from dates. A file
    left over where the write path clears first (main) counts as a difference."""
    bad = 0
    there = [*(root / sg.DATA_DIR).glob("sc_smp_*"), *(root / sg.LICENCES_DIR).rglob("*")]
    for rel in sorted(p.relative_to(root).as_posix() for p in there if p.is_file()):
        if rel not in files:
            print(f"left over: {rel}")
            bad += 1
    man_rel = sg.MANIFEST_JSON.as_posix()
    md_rel = sg.MANIFEST_MD.as_posix()
    dates_only = False
    for rel, data in files.items():
        p = root / rel
        if not p.exists():
            print(f"missing: {rel}")
            bad += 1
        elif p.read_bytes() != data:
            if rel == man_rel and without_dates(json.loads(data)) == without_dates(sg.read_json(p)):
                dates_only = True
                continue
            if rel == md_rel and dates_only and \
                    p.read_bytes() == manifest_markdown(sg.read_json(root / man_rel)).encode("utf-8"):
                continue
            print(f"differs: {rel}")
            bad += 1
    if dates_only:
        print("manifest: same apart from download dates or library versions")
    return bad


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--cache", type=Path, default=sg.default_cache())
    ap.add_argument("--sources", type=Path, default=sg.ROOT / sg.SOURCES_FILE)
    ap.add_argument("--recipe", type=Path, default=sg.ROOT / sg.RECIPE_FILE)
    ap.add_argument("--credits", type=Path, default=sg.ROOT / sg.CREDITS_FILE)
    ap.add_argument("--out-root", type=Path, default=sg.ROOT)
    ap.add_argument("--only", nargs="+")
    ap.add_argument("--measure", action="store_true", help="build and report, write nothing")
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--allow-held", action="store_true")
    args = ap.parse_args()

    if args.allow_held and args.out_root.resolve().is_relative_to(sg.ROOT.resolve()):
        sg.die("--allow-held needs an --out-root outside the repository")
    sources = sg.load_sources(args.sources)
    recipe = sg.load_recipe(args.recipe)
    logs = load_logs(args.cache, sources)
    try:
        instruments, per_ins = build_all(recipe, sources, logs, args.cache, args.allow_held, args.only)
    except ZoneError as e:
        sg.die(str(e))
    zones = [b for built in per_ins for b in built]
    total = sum(b["bytes"] for b in zones)
    flagged = [b for b in zones if b["flags"]]
    print(f"\n{len(zones)} zones in {len(instruments)} instruments, {total} bytes; {len(flagged)} flagged")
    for ins, built in zip(instruments, per_ins):
        print(f"  {ins['id']:<18} {len(built)} zones {sum(b['bytes'] for b in built):7d} B")
    if args.only or args.measure:
        return 0

    try:
        credits = sgcredits.load_credits(args.credits)
        files = outputs(instruments, per_ins, sources, logs, args.cache, credits)
    except (ZoneError, ValueError) as e:
        sg.die(str(e))
    if args.check:
        bad = check_against(files, args.out_root)
        print("rebuild matches the committed files" if not bad else f"{bad} files differ")
        return 1 if bad else 0

    data_dir = args.out_root / sg.DATA_DIR
    if data_dir.exists():
        for old in data_dir.glob("sc_smp_*"):
            old.unlink()
    lic_dir = args.out_root / sg.LICENCES_DIR
    if lic_dir.exists():
        shutil.rmtree(lic_dir)
    for rel, data in files.items():
        p = args.out_root / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_bytes(data)
    print(f"wrote {len(files)} files under {args.out_root}")
    sg.write_json(args.cache / "shipped-originals.json", private_index(per_ins))
    return 0


if __name__ == "__main__":
    sys.exit(main())
