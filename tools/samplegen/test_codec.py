#!/usr/bin/env python3
"""Tests of the block codec and the interpolation table (tools/samplegen/FORMAT.md).

Run: python -I tools/samplegen/test_codec.py        (needs numpy for the encoder)
"""

from __future__ import annotations

import math
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import numpy as np  # noqa: E402

import sgcodec as codec  # noqa: E402


def tone(n: int, period: float, amp: float, seed: int = 1) -> np.ndarray:
    """A few partials and a little noise: something like an instrument."""
    rng = np.random.default_rng(seed)
    t = np.arange(n)
    x = (np.sin(2 * math.pi * t / period) + 0.4 * np.sin(4 * math.pi * t / period + 1.0)
         + 0.2 * np.sin(10 * math.pi * t / period + 2.0) + 0.02 * rng.standard_normal(n))
    return np.round(x / np.max(np.abs(x)) * amp).astype(np.int64)


def voice_decode(data: bytes, loop_block: int, passes: int) -> tuple[list[int], list[list[int]]]:
    """Decode as a playing voice does: one block at a time, history carried across the
    jump from the end block back to the loop block. Returns the lead-in and each pass."""
    blocks = len(data) // codec.BLOCK_BYTES
    h1 = h2 = 0
    lead: list[int] = []
    for b in range(loop_block):
        s, h1, h2 = codec.decode_block(data[b * 9: b * 9 + 9], h1, h2)
        lead.extend(s)
    out = []
    for _ in range(passes):
        this: list[int] = []
        for b in range(loop_block, blocks):
            s, h1, h2 = codec.decode_block(data[b * 9: b * 9 + 9], h1, h2)
            this.extend(s)
        out.append(this)
    return lead, out


def snr(a, b) -> float:
    a = np.asarray(a, dtype=np.float64)
    b = np.asarray(b, dtype=np.float64)
    err = float(np.sum((a - b) ** 2))
    return 99.0 if err == 0 else 10 * math.log10(float(np.sum(a * a)) / err)


class Kernel(unittest.TestCase):
    def test_shape(self):
        k = codec.KERNEL
        self.assertEqual(len(k), 513)
        self.assertEqual(k[512], 0)
        self.assertEqual(k[0] + 2 * k[256], codec.KERNEL_UNITY)   # exact on a sample
        self.assertTrue(all(a >= b for a, b in zip(k, k[1:])))     # never rises
        self.assertTrue(all(v >= 0 for v in k))

    def test_formula(self):
        a = codec.KERNEL_SHARPNESS
        floor = math.exp(-4 * a)
        scale = 2048 / ((1 - floor) + 2 * (math.exp(-a) - floor))
        for j in (0, 1, 100, 256, 300, 511):
            want = math.floor(scale * (math.exp(-a * (j / 256) ** 2) - floor) + 0.5)
            self.assertEqual(codec.KERNEL[j], want)
        self.assertEqual(codec.KERNEL[0], 1310)
        self.assertEqual(codec.KERNEL[256], 369)

    def test_gain_is_flat(self):
        lo, hi = codec.kernel_dc_range()
        self.assertGreaterEqual(lo, 2048)
        self.assertLessEqual(hi, 2048 + 8)   # under 0.04 dB of ripple, never under unity

    def test_full_scale_does_not_overflow_32_bits(self):
        _, hi = codec.kernel_dc_range()
        self.assertLess(hi * 32768, 2 ** 31)


class Decoder(unittest.TestCase):
    def test_header_and_nibbles(self):
        # shift 3, filter 0, end: nibbles 1, -1, 7, -8 then zeros
        block = bytes([(3 << 4) | codec.FLAG_END, 0x1F, 0x78, 0, 0, 0, 0, 0, 0])
        pcm, loops = codec.decode(block)
        self.assertEqual(pcm[:4], [8, -8, 56, -64])
        self.assertFalse(loops)

    def test_prediction_floors(self):
        # filter 1, shift 0, all nibbles 0 after a first -1: each step is floor(60 h / 64)
        b0 = bytes([(0 << 4) | (0 << 2), 0xF0, 0, 0, 0, 0, 0, 0, 0])
        s, h1, h2 = codec.decode_block(b0, 0, 0)
        self.assertEqual(s[0], -1)
        b1 = bytes([(0 << 4) | (1 << 2), 0, 0, 0, 0, 0, 0, 0, 0])
        s, _, _ = codec.decode_block(b1, -1, 0)
        self.assertEqual(s, [-1] * 16)      # floor(-60 / 64) is -1, not 0
        s, _, _ = codec.decode_block(b1, 1, 0)
        self.assertEqual(s, [0] * 16)       # floor(60 / 64) is 0

    def test_filters(self):
        for f, (a, c) in enumerate(codec.FILTERS):
            block = bytes([(0 << 4) | (f << 2), 0, 0, 0, 0, 0, 0, 0, 0])
            s, _, _ = codec.decode_block(block, 1000, -700)
            self.assertEqual(s[0], (a * 1000 + c * -700) >> 6)
            self.assertEqual(s[1], (a * s[0] + c * 1000) >> 6)
        self.assertEqual(codec.FILTERS, ((0, 0), (60, 0), (122, -60), (115, -52)))

    def test_clamp(self):
        block = bytes([(12 << 4), 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77])
        s, _, _ = codec.decode_block(block, 0, 0)
        self.assertEqual(s[0], 7 * 4096)
        self.assertTrue(all(v <= 32767 for v in s))
        block = bytes([(12 << 4) | (1 << 2), 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77, 0x77])
        s, _, _ = codec.decode_block(block, 0, 0)
        self.assertEqual(max(s), 32767)

    def test_reserved_shift_and_missing_end(self):
        with self.assertRaises(ValueError):
            codec.decode(bytes([(13 << 4) | codec.FLAG_END] + [0] * 8))
        with self.assertRaises(ValueError):
            codec.decode(bytes(9))
        with self.assertRaises(ValueError):
            codec.decode(bytes(10))


class Encoder(unittest.TestCase):
    def test_flags(self):
        pcm = tone(16 * 20, 37.0, 20000)
        data = codec.encode(pcm, None)
        self.assertEqual(len(data), 20 * 9)
        self.assertTrue(all(data[b * 9] & 3 == 0 for b in range(19)))
        self.assertEqual(data[19 * 9] & 3, codec.FLAG_END)
        data = codec.encode(pcm, 4)
        self.assertEqual(data[19 * 9] & 3, codec.FLAG_END | codec.FLAG_LOOP)
        self.assertTrue(all((data[b * 9] >> 4) <= codec.MAX_SHIFT for b in range(20)))

    def test_silence_and_small_signals(self):
        self.assertEqual(codec.decode(codec.encode(np.zeros(64, dtype=np.int64)))[0], [0] * 64)
        small = np.array([3, -2, 1, 0, -7, 7, -8, 5] * 4, dtype=np.int64)
        self.assertEqual(codec.decode(codec.encode(small))[0], list(small))

    def test_round_trip_quality(self):
        for period, amp, want in ((180.0, 28000, 38.0), (40.0, 28000, 30.0), (11.0, 20000, 18.0)):
            pcm = tone(16 * 200, period, amp)
            got, _ = codec.decode(codec.encode(pcm))
            self.assertGreater(snr(pcm, got), want, f"period {period}")

    def test_full_scale_does_not_wrap(self):
        t = np.arange(16 * 60)
        pcm = np.round(32767 * np.sign(np.sin(2 * math.pi * t / 50.0))).astype(np.int64)
        got, _ = codec.decode(codec.encode(pcm))
        got = np.array(got)
        self.assertTrue(np.all(np.sign(got[5:]) * np.sign(pcm[5:]) >= 0))   # no sign flips
        self.assertTrue(np.all((got >= -32768) & (got <= 32767)))
        self.assertGreater(snr(pcm, got), 15.0)

    def test_encoder_is_deterministic(self):
        pcm = tone(16 * 100, 61.3, 25000, seed=5)
        self.assertEqual(codec.encode(pcm, 30), codec.encode(pcm.copy(), 30))

    def test_length_must_be_whole_blocks(self):
        with self.assertRaises(ValueError):
            codec.encode(np.zeros(17, dtype=np.int64))


class Loop(unittest.TestCase):
    """The first block of a loop must decode the same whichever way it is entered."""

    def cases(self):
        for seed, period, loop_block, blocks in ((1, 64.0, 10, 30), (2, 23.7, 3, 12),
                                                 (3, 160.0, 20, 60), (4, 9.1, 1, 5),
                                                 (5, 400.0, 7, 57)):
            yield seed, tone(16 * blocks, period, 26000, seed), loop_block

    def test_loop_block_uses_filter_0(self):
        for _, pcm, lb in self.cases():
            data = codec.encode(pcm, lb)
            self.assertEqual(codec.block_filter(data, lb), 0)

    def test_every_pass_is_the_same(self):
        for seed, pcm, lb in self.cases():
            data = codec.encode(pcm, lb)
            whole, loops = codec.decode(data)
            self.assertTrue(loops)
            lead, passes = voice_decode(data, lb, 5)
            self.assertEqual(lead + passes[0], whole, f"seed {seed}")
            for p in passes[1:]:
                self.assertEqual(p, passes[0], f"seed {seed}")
            self.assertTrue(codec.loop_is_exact(data, lb))

    def test_the_rule_is_needed(self):
        """Without it, a loop entered from its own end decodes differently: take data
        coded with no loop in mind and treat block `lb` as the loop start."""
        differs = 0
        for _, pcm, lb in self.cases():
            data = bytearray(codec.encode(pcm, None))
            data[-9] |= codec.FLAG_LOOP
            if codec.block_filter(bytes(data), lb) != 0:
                _, passes = voice_decode(bytes(data), lb, 2)
                differs += passes[0] != passes[1]
        self.assertGreater(differs, 0)

    def test_loop_costs_little(self):
        for _, pcm, lb in self.cases():
            free, _ = codec.decode(codec.encode(pcm, None))
            tied, _ = codec.decode(codec.encode(pcm, lb))
            self.assertGreater(snr(pcm, tied), snr(pcm, free) - 6.0)


class Render(unittest.TestCase):
    def test_numpy_and_plain_agree(self):
        pcm = [int(v) for v in tone(16 * 12, 31.0, 30000)]
        for loop_start in (None, 48):
            for step in (65536, 107479, 20001, 250000):
                fast = codec.render(pcm, loop_start, step, 900)
                slow = codec.render_plain(pcm, loop_start, step, 900)
                self.assertEqual([int(v) for v in fast], slow)

    def test_unity_step_is_a_gentle_low_pass(self):
        pcm = [1000] * 64
        out = codec.render_plain(pcm, 0, 65536, 40)
        self.assertEqual(out[5:], [1000] * 35)        # weights sum to 2048 on a sample
        self.assertEqual(out[0], (1310 + 369) * 1000 >> 11)   # nothing before the start

    def test_loop_wraps(self):
        pcm = list(range(0, 3200, 100))               # 32 samples
        out = codec.render_plain(pcm, 16, 65536, 80)
        self.assertEqual(out[40:48], out[56:64])      # the loop is 16 samples long

    def test_the_sample_behind_a_wrap_is_the_last_of_the_loop(self):
        out = codec.render_plain([0] * 16 + [4096] * 16, 16, 65536, 64)
        self.assertEqual(out[16], (1310 + 369) * 4096 >> 11)   # first entry: the zero before the loop
        self.assertEqual(out[32], 4096)                        # after a wrap: the zone's last sample
        self.assertEqual(out[48], 4096)

    def test_one_shot_ends_in_silence(self):
        out = codec.render_plain([500] * 32, None, 65536, 40)
        self.assertEqual(out[34:], [0] * 6)

    def test_hash(self):
        self.assertEqual(codec.fnv1a64([]), 0xCBF29CE484222325)
        self.assertEqual(codec.fnv1a64([0x6261]), 0x089C4407B545986A)   # the bytes "ab"


if __name__ == "__main__":
    unittest.main()
