"""The sample block format: reference encoder, reference decoder, interpolation.

FORMAT.md is the specification; this file is its reference implementation. The
decoder and the interpolation use integers only, so a C decoder written from the
specification gives the same numbers.

A sample is a run of 9-byte blocks. Each block holds 16 samples as 4-bit steps,
scaled by a per-block shift and added to a prediction from the two samples before.
"""

from __future__ import annotations

import hashlib
import math

try:  # only the encoder and the fast renderer need numpy; decoding does not
    import numpy as np
except Exception:  # noqa: BLE001
    np = None

BLOCK_SAMPLES = 16
BLOCK_BYTES = 9
MAX_SHIFT = 12

FLAG_END = 0x01
FLAG_LOOP = 0x02

# Prediction filters: p = (a * h1 + b * h2) >> 6 (floor), h1 the sample before.
FILTERS = ((0, 0), (60, 0), (122, -60), (115, -52))

# Interpolation kernel: K[j] for j = 0..512, the weight at a distance of j/256 samples.
KERNEL_SHARPNESS = 1.25
KERNEL_UNITY = 2048
KERNEL_SHIFT = 11


def make_kernel() -> list[int]:
    """K[j] = round(S * (exp(-a (j/256)^2) - exp(-4a))), S set so K[0] + 2 K[256] is 2048."""
    a = KERNEL_SHARPNESS
    floor = math.exp(-4.0 * a)
    scale = KERNEL_UNITY / ((1.0 - floor) + 2.0 * (math.exp(-a) - floor))
    k = [int(math.floor(scale * (math.exp(-a * (j / 256.0) ** 2) - floor) + 0.5)) for j in range(513)]
    k[512] = 0
    return k


KERNEL = make_kernel()


def kernel_sha256() -> str:
    return hashlib.sha256(b"".join(v.to_bytes(2, "little") for v in KERNEL)).hexdigest()


def kernel_dc_range() -> tuple[int, int]:
    """Smallest and largest sum of the four weights over the 256 phases."""
    sums = [KERNEL[256 + p] + KERNEL[p] + KERNEL[256 - p] + KERNEL[512 - p] for p in range(256)]
    return min(sums), max(sums)


def _clamp16(v: int) -> int:
    return -32768 if v < -32768 else 32767 if v > 32767 else v


def decode(data: bytes) -> tuple[list[int], bool]:
    """All samples of a run of blocks, and whether its last block asks for a loop.

    Decoding stops after the first block with the end flag. History starts at zero.
    """
    if len(data) % BLOCK_BYTES:
        raise ValueError("length is not a whole number of blocks")
    out: list[int] = []
    h1 = h2 = 0
    loops = False
    for b in range(0, len(data), BLOCK_BYTES):
        head = data[b]
        shift = head >> 4
        a, c = FILTERS[(head >> 2) & 3]
        if shift > MAX_SHIFT:
            raise ValueError(f"block {b // BLOCK_BYTES}: shift {shift} is reserved")
        for i in range(BLOCK_SAMPLES):
            byte = data[b + 1 + (i >> 1)]
            nib = (byte >> 4) if (i & 1) == 0 else (byte & 15)
            if nib >= 8:
                nib -= 16
            s = _clamp16(((a * h1 + c * h2) >> 6) + nib * (1 << shift))
            out.append(s)
            h2, h1 = h1, s
        if head & FLAG_END:
            loops = bool(head & FLAG_LOOP)
            if b + BLOCK_BYTES != len(data):
                raise ValueError("data after the end block")
            return out, loops
    raise ValueError("no end block")


def decode_block(block: bytes, h1: int, h2: int) -> tuple[list[int], int, int]:
    """One block from a given history: what a voice does. Returns samples, h1, h2."""
    head = block[0]
    shift = head >> 4
    a, c = FILTERS[(head >> 2) & 3]
    out = []
    for i in range(BLOCK_SAMPLES):
        byte = block[1 + (i >> 1)]
        nib = (byte >> 4) if (i & 1) == 0 else (byte & 15)
        if nib >= 8:
            nib -= 16
        s = _clamp16(((a * h1 + c * h2) >> 6) + nib * (1 << shift))
        out.append(s)
        h2, h1 = h1, s
    return out, h1, h2


_TABLES = None


def _tables():
    """One entry per (shift, filter) pair, shifts in the outer order."""
    global _TABLES
    if _TABLES is None:
        if np is None:
            raise RuntimeError("the encoder needs numpy")
        shifts = np.repeat(np.arange(MAX_SHIFT + 1, dtype=np.int64), 4)
        filt = np.tile(np.arange(4, dtype=np.int64), MAX_SHIFT + 1)
        a = np.array([FILTERS[f][0] for f in filt], dtype=np.int64)
        c = np.array([FILTERS[f][1] for f in filt], dtype=np.int64)
        _TABLES = (shifts, filt, a, c, (np.int64(1) << shifts) >> 1)
    return _TABLES


def encode(pcm, loop_block: int | None = None) -> bytes:
    """Encode int16 samples (a whole number of blocks).

    Every shift and filter is tried for each block with the decoder in the loop, and
    the pair with the least squared error is kept (ties go to the lower shift, then
    the lower filter). The block at `loop_block` is held to filter 0, so it decodes
    to the same samples whatever came before it: that is what makes every pass of a
    loop identical to the first. The last block carries the end flag, and the loop
    flag when there is a loop.
    """
    pcm = [int(v) for v in pcm]
    if len(pcm) == 0 or len(pcm) % BLOCK_SAMPLES:
        raise ValueError("sample count must be a positive multiple of 16")
    nblocks = len(pcm) // BLOCK_SAMPLES
    if loop_block is not None and not 0 <= loop_block < nblocks:
        raise ValueError("loop block out of range")
    _SHIFTS, _FILT, _A, _C, _HALF = _tables()
    out = bytearray()
    h1 = h2 = 0
    only0 = _FILT == 0
    for b in range(nblocks):
        tgt = pcm[b * 16: b * 16 + 16]
        H1 = np.full(len(_SHIFTS), h1, dtype=np.int64)
        H2 = np.full(len(_SHIFTS), h2, dtype=np.int64)
        err = np.zeros(len(_SHIFTS), dtype=np.int64)
        nibs = np.empty((16, len(_SHIFTS)), dtype=np.int64)
        for i in range(16):
            p = (_A * H1 + _C * H2) >> 6
            q = ((tgt[i] - p) + _HALF) >> _SHIFTS
            np.clip(q, -8, 7, out=q)
            s = p + (q << _SHIFTS)
            np.clip(s, -32768, 32767, out=s)
            e = s - tgt[i]
            err += e * e
            H2 = H1
            H1 = s
            nibs[i] = q
        if b == loop_block:
            err = np.where(only0, err, np.iinfo(np.int64).max)
        best = int(np.argmin(err))
        head = (int(_SHIFTS[best]) << 4) | (int(_FILT[best]) << 2)
        if b == nblocks - 1:
            head |= FLAG_END | (FLAG_LOOP if loop_block is not None else 0)
        out.append(head)
        col = nibs[:, best]
        for i in range(0, 16, 2):
            out.append(((int(col[i]) & 15) << 4) | (int(col[i + 1]) & 15))
        h1, h2 = int(H1[best]), int(H2[best])
    return bytes(out)


def loop_is_exact(data: bytes, loop_block: int) -> bool:
    """True when the loop decodes to the same samples on the second pass as on the
    first, entering it from the end of the data and not from the block before."""
    first, loops = decode(data)
    if not loops:
        return False
    h1, h2 = first[-1], first[-2]
    again: list[int] = []
    for b in range(loop_block * BLOCK_BYTES, len(data), BLOCK_BYTES):
        blk, h1, h2 = decode_block(data[b: b + BLOCK_BYTES], h1, h2)
        again.extend(blk)
    return again == first[loop_block * BLOCK_SAMPLES:]


def render(samples, loop_start: int | None, step_q16: int, frames: int) -> np.ndarray:
    """Play decoded samples at a fixed step with the four-point kernel.

    samples: decoded int16 values. loop_start: sample index the end wraps to, or None
    for a one-shot (silence after the end). step_q16: source samples per output frame
    times 65536. Returns `frames` int16 values. Position starts at sample 0.
    """
    src = np.asarray(samples, dtype=np.int64)
    n = len(src)
    pos = np.arange(frames, dtype=np.int64) * int(step_q16)
    idx = pos >> 16
    ph = (pos >> 8) & 255
    k = np.asarray(KERNEL, dtype=np.int64)

    def tap(offset: int) -> np.ndarray:
        i = idx + offset
        if loop_start is None:
            ok = (i >= 0) & (i < n)
            return np.where(ok, src[np.clip(i, 0, n - 1)], 0)
        length = n - loop_start
        wrapped = np.where(i < n, i, loop_start + (i - loop_start) % length)
        return np.where(wrapped >= 0, src[np.clip(wrapped, 0, n - 1)], 0)

    acc = (k[256 + ph] * tap(-1) + k[ph] * tap(0) + k[256 - ph] * tap(1) + k[512 - ph] * tap(2))
    return np.clip(acc >> KERNEL_SHIFT, -32768, 32767).astype(np.int16)


def render_plain(samples, loop_start, step_q16: int, frames: int) -> list[int]:
    """The same as render(), in plain integers and without numpy."""
    n = len(samples)
    length = n - loop_start if loop_start is not None else 0
    out = []

    def tap(i: int) -> int:
        if i < 0:
            return 0
        if i < n:
            return samples[i]
        if loop_start is None:
            return 0
        return samples[loop_start + (i - loop_start) % length]

    pos = 0
    for _ in range(frames):
        i = pos >> 16
        ph = (pos >> 8) & 255
        acc = (KERNEL[256 + ph] * tap(i - 1) + KERNEL[ph] * tap(i)
               + KERNEL[256 - ph] * tap(i + 1) + KERNEL[512 - ph] * tap(i + 2))
        out.append(_clamp16(acc >> KERNEL_SHIFT))
        pos += step_q16
    return out


def fnv1a64(values) -> int:
    """FNV-1a over 16-bit values, low byte first: the hash the C check prints."""
    h = 0xCBF29CE484222325
    for v in values:
        v &= 0xFFFF
        h = ((h ^ (v & 0xFF)) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
        h = ((h ^ (v >> 8)) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


def seam_measures(pcm, loop_start: int) -> tuple[float, float]:
    """Two click measures for the wrap from the last sample back to the loop start,
    each against the same thing inside the loop, so 1 means a seam like any other
    place in the loop.

    step: the jump across the wrap over the RMS jump between neighbours.
    kink: the larger of the two second differences that span the wrap, over the RMS
    second difference.
    """
    loop = [int(v) for v in pcm[loop_start:]]
    n = len(loop)
    d1 = [loop[i + 1] - loop[i] for i in range(n - 1)]
    d2 = [d1[i + 1] - d1[i] for i in range(n - 2)]
    usual1 = max(math.sqrt(sum(v * v for v in d1) / max(len(d1), 1)), 1.0)
    usual2 = max(math.sqrt(sum(v * v for v in d2) / max(len(d2), 1)), 1.0)
    step = abs(loop[0] - loop[-1]) / usual1
    k1 = abs(loop[0] - 2 * loop[-1] + loop[-2])
    k2 = abs(loop[1] - 2 * loop[0] + loop[-1])
    return step, max(k1, k2) / usual2


def block_filter(data: bytes, block: int) -> int:
    return (data[block * BLOCK_BYTES] >> 2) & 3
