"""Reading originals and the signal steps between an original and a shipped sample.

Only numpy is required. Originals are read with a plain decoder: the `wave` module
for PCM WAV, the `soundfile` package for FLAC and anything else. Nothing is shelled
out to, and a file is only ever parsed as audio.

All steps are deterministic. Sums are taken with numpy's own reductions (no BLAS).
"""

from __future__ import annotations

import math
import wave
from pathlib import Path

import numpy as np

try:  # optional: needed for FLAC, and for WAV files the wave module cannot read
    import soundfile as _sf
except Exception:  # noqa: BLE001
    _sf = None


def have_soundfile() -> bool:
    return _sf is not None


def reader_versions() -> dict:
    v = {"numpy": np.__version__}
    if _sf is not None:
        v["soundfile"] = _sf.__version__
        v["libsndfile"] = _sf.__libsndfile_version__
    return v


def _read_wave(path: Path):
    with wave.open(str(path), "rb") as w:
        ch, width, rate, n = w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes()
        raw = w.readframes(n)
    if width == 2:
        a = np.frombuffer(raw, dtype="<i2").astype(np.float64) / 32768.0
    elif width == 3:
        b = np.frombuffer(raw, dtype=np.uint8).reshape(-1, 3).astype(np.int32)
        v = b[:, 0] | (b[:, 1] << 8) | (b[:, 2] << 16)
        v = np.where(v >= 1 << 23, v - (1 << 24), v)
        a = v.astype(np.float64) / 8388608.0
    elif width == 4:
        a = np.frombuffer(raw, dtype="<i4").astype(np.float64) / 2147483648.0
    else:
        raise ValueError(f"{path.name}: {8 * width}-bit WAV is not read")
    return a.reshape(-1, ch), rate, f"PCM_{8 * width}"


def read_audio(path: Path):
    """Returns (float64 frames x channels, rate, format text)."""
    suffix = path.suffix.lower()
    if suffix == ".wav":
        try:
            return _read_wave(path)
        except (wave.Error, ValueError):
            if _sf is None:
                raise
    if _sf is None:
        raise RuntimeError(
            f"{path.name}: reading this file needs the 'soundfile' package "
            "(pip install soundfile); it is not installed")
    data, rate = _sf.read(str(path), dtype="float64", always_2d=True)
    info = _sf.info(str(path))
    return data, rate, f"{info.format}/{info.subtype}"


def to_mono(frames: np.ndarray, channel: str) -> np.ndarray:
    if frames.shape[1] == 1:
        return frames[:, 0].copy()
    if channel in ("mix", "mono"):
        return frames.mean(axis=1)
    if channel in ("left", "l"):
        return frames[:, 0].copy()
    if channel in ("right", "r"):
        return frames[:, 1].copy()
    raise ValueError(f"channel {channel!r}")


def highpass(x: np.ndarray, rate: float, hz: float) -> np.ndarray:
    """Two-pole high-pass (Q 0.7071), to take out rumble and DC."""
    if hz <= 0:
        return x
    w0 = 2.0 * math.pi * hz / rate
    alpha = math.sin(w0) / (2.0 * 0.70710678118654752)
    c = math.cos(w0)
    a0 = 1.0 + alpha
    b0, b1, b2 = (1.0 + c) / 2.0 / a0, -(1.0 + c) / a0, (1.0 + c) / 2.0 / a0
    a1, a2 = -2.0 * c / a0, (1.0 - alpha) / a0
    y = np.empty_like(x)
    x1 = x2 = y1 = y2 = 0.0
    xs = x.tolist()
    out = [0.0] * len(xs)
    for i, v in enumerate(xs):
        o = b0 * v + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2
        x2, x1 = x1, v
        y2, y1 = y1, o
        out[i] = o
    y[:] = out
    return y


def find_onset(x: np.ndarray, rate: float, threshold_db: float, preroll_ms: float) -> int:
    """First sample above the threshold (relative to the peak), less a short pre-roll."""
    peak = float(np.max(np.abs(x)))
    if peak <= 0:
        return 0
    thr = peak * 10.0 ** (threshold_db / 20.0)
    first = int(np.argmax(np.abs(x) >= thr))
    return max(0, first - int(round(preroll_ms * rate / 1000.0)))


def _corr_valid(x: np.ndarray, start: int, win: np.ndarray, lag_lo: int, lag_hi: int):
    """Normalised correlation of `win` with x at lags lag_lo..lag_hi from `start`."""
    n = len(win)
    seg = x[start + lag_lo: start + lag_hi + n]
    if n * (len(seg) - n + 1) > 4_000_000:
        size = 1 << (len(seg) - 1).bit_length()
        spec = np.fft.rfft(seg, size) * np.conj(np.fft.rfft(win, size))
        num = np.fft.irfft(spec, size)[: len(seg) - n + 1]
    else:
        num = np.correlate(seg, win, mode="valid")
    csum = np.concatenate(([0.0], np.cumsum(seg * seg)))
    e_seg = csum[n:] - csum[:-n]
    e_win = float(np.sum(win * win))
    den = np.sqrt(np.maximum(e_seg * e_win, 1e-30))
    return num / den, e_win, e_seg


def _parabola(y_m: float, y_0: float, y_p: float) -> float:
    d = y_m - 2.0 * y_0 + y_p
    if abs(d) < 1e-20:
        return 0.0
    return max(-0.5, min(0.5, 0.5 * (y_m - y_p) / d))


def detect_pitch(x: np.ndarray, rate: float, at: int, lo_hz: float, hi_hz: float,
                 span_s: float = 0.0):
    """Fundamental near `at` between lo_hz and hi_hz by autocorrelation.

    Returns (hz, strength). With a wide range it prefers the shortest period whose
    correlation is within a little of the best, to avoid octave errors.
    """
    lag_lo = max(2, int(math.floor(rate / hi_hz)))
    lag_hi = int(math.ceil(rate / lo_hz))
    n = max(int(span_s * rate), 4 * lag_hi, 1024)
    if at + lag_hi + n + 2 > len(x):
        at = max(0, len(x) - (lag_hi + n + 2))
    if at + lag_hi + n + 2 > len(x):
        n = len(x) - at - lag_hi - 2
        if n < 2 * lag_hi:
            return 0.0, 0.0
    win = x[at: at + n]
    r, _, _ = _corr_valid(x, at, win, lag_lo - 1, lag_hi + 1)
    core = r[1:-1]
    best = float(np.max(core))
    if best <= 0:
        return 0.0, 0.0
    peaks = [i for i in range(len(core))
             if r[i + 1] >= r[i] and r[i + 1] >= r[i + 2] and core[i] >= best - 0.04]
    i = peaks[0] if peaks else int(np.argmax(core))
    frac = _parabola(float(r[i]), float(r[i + 1]), float(r[i + 2]))
    lag = lag_lo + i + frac
    return rate / lag, float(core[i])


def mean_pitch(x: np.ndarray, rate: float, start: int, length: float, lo_hz: float, hi_hz: float,
               points: int = 24):
    """The pitch of a stretch whose pitch moves (vibrato, many players): the mean, in
    cents, of the pitch read at `points` places along it. Returns (hz, spread in cents
    between the lowest and the highest reading, readings used)."""
    cents = []
    for k in range(points):
        at = start + int(length * k / points)
        hz, strength = detect_pitch(x, rate, at, lo_hz, hi_hz)
        if hz > 0 and strength >= 0.5:
            cents.append(1200.0 * math.log2(hz / lo_hz))
    if len(cents) < points // 3:
        return 0.0, 0.0, len(cents)
    mean = sum(cents) / len(cents)
    return lo_hz * 2.0 ** (mean / 1200.0), max(cents) - min(cents), len(cents)


def refine_period(x: np.ndarray, at: int, period: float, max_lag: int) -> float:
    """Sharpen a period estimate by following the correlation peak out to longer
    lags: 4 periods, 16, 64 and so on, as far as max_lag."""
    n = max(int(4 * period), 1024)
    if at + n + 8 > len(x):
        return period
    win = x[at: at + n]
    mult = 4
    while mult * period * 1.02 + 2 <= max_lag and at + mult * period * 1.02 + n + 4 <= len(x):
        centre = mult * period
        lo = int(math.floor(centre - 0.3 * period)) - 1
        hi = int(math.ceil(centre + 0.3 * period)) + 1
        r, _, _ = _corr_valid(x, at, win, lo, hi)
        i = int(np.argmax(r[1:-1])) + 1
        if r[i] < 0.5:
            break
        period = (lo + i + _parabola(float(r[i - 1]), float(r[i]), float(r[i + 1]))) / mult
        mult *= 4
    return period


def find_loop(x: np.ndarray, rate: float, onset: int, loop_at: float, loop_len: float,
              xfade: float, spread: float, steps: int, tol: float, period: float = 0.0):
    """Choose a loop start s and length T (in input samples, T fractional).

    For each trial start the length is the lag near `loop_len` at which the signal
    around the start best matches itself (normalised correlation over the crossfade
    window either side of the splice). With a period given, only lengths within a
    fifth of a period of a whole number of periods are considered, so a strong
    octave partial cannot pull the loop to a half period. Returns a dict, or raises
    if the file is short or no such length is within the tolerance.
    """
    half = max(int(round(xfade * rate)), 64)
    t_lo = int(math.floor(loop_len * rate * (1.0 - tol)))
    t_hi = int(math.ceil(loop_len * rate * (1.0 + tol)))
    centre = onset + int(round(loop_at * rate))
    offsets = [0] if steps <= 1 else [
        int(round(spread * rate * (2.0 * k / (steps - 1) - 1.0))) for k in range(steps)]
    best = None
    for off in offsets:
        s = centre + off
        if s - half < onset or s + t_hi + half + 2 > len(x):
            continue
        win = x[s - half: s + half]
        r, e_win, e_seg = _corr_valid(x, s - half, win, t_lo - 1, t_hi + 1)
        score = r[1:-1].copy()
        if period > 0:
            cycles = np.arange(t_lo, t_lo + len(score), dtype=np.float64) / period
            score[np.abs(cycles - np.round(cycles)) > 0.2] = -2.0
            if np.all(score == -2.0):
                raise ValueError("no whole number of periods is near the loop length asked for")
        i = int(np.argmax(score)) + 1
        rho = float(r[i])
        if best is None or rho > best["match"]:
            frac = _parabola(float(r[i - 1]), float(r[i]), float(r[i + 1]))
            best = {"start": s, "length": (t_lo - 1 + i) + frac, "match": rho,
                    "level_ratio": math.sqrt(e_win / max(float(e_seg[i]), 1e-30))}
    if best is None:
        raise ValueError("the original is too short for the loop asked for")
    return best


def quiet_start(x: np.ndarray, start: int, period: float, block: int) -> int:
    """Move a loop start by less than one period to where the next `block` input
    samples are quietest. The first block of a loop is coded without prediction,
    so a quiet one costs least."""
    span = max(1, int(round(period)))
    if start + span + block + 1 > len(x) or span < 2:
        return start
    a = np.abs(x[start: start + span + block])
    peaks = np.array([float(np.max(a[i: i + block])) for i in range(span)])
    return start + int(np.argmin(peaks))


def kaiser_sinc_resample(x: np.ndarray, t0: float, step: float, count: int,
                         cutoff: float, half_width: int = 24, beta: float = 9.0) -> np.ndarray:
    """Values of band-limited x at times t0 + m*step (in input samples), m < count.

    cutoff is in cycles per input sample (0.5 is the input's Nyquist). The kernel is
    a Kaiser-windowed sinc reaching half_width zero crossings either side.
    Input outside the array counts as silence.
    """
    cutoff = min(cutoff, 0.5)
    reach = int(math.ceil(half_width / (2.0 * cutoff)))
    taps = np.arange(-reach + 1, reach + 1, dtype=np.float64)
    i0_beta = float(np.i0(beta))
    out = np.empty(count, dtype=np.float64)
    pad = np.concatenate((np.zeros(reach + 1), x, np.zeros(reach + 2)))
    chunk = 4096
    for a in range(0, count, chunk):
        m = np.arange(a, min(count, a + chunk), dtype=np.float64)
        t = t0 + m * step
        base = np.floor(t)
        frac = t - base
        d = taps[None, :] - frac[:, None]            # tap position minus the wanted time
        u = d / reach
        w = np.where(np.abs(u) < 1.0,
                     np.i0(beta * np.sqrt(np.maximum(0.0, 1.0 - u * u))) / i0_beta, 0.0)
        h = 2.0 * cutoff * np.sinc(2.0 * cutoff * d) * w
        idx = base.astype(np.int64)[:, None] + taps.astype(np.int64)[None, :] + (reach + 1)
        np.clip(idx, 0, len(pad) - 1, out=idx)
        out[a: a + len(m)] = np.sum(pad[idx] * h, axis=1)
    return out


def decay_rate(x: np.ndarray, rate: float, start: int, span_s: float = 1.2) -> float:
    """How fast the sound is dying after `start`, in dB per second (0 if it is not):
    the slope of a straight line through the levels of 60 ms windows over `span_s`,
    which rides over the slow beating a single pair of windows would be fooled by."""
    n = int(0.06 * rate)
    count = min(int(span_s * rate), len(x) - start) // n
    if count < 4:
        return 0.0
    levels = []
    for k in range(count):
        seg = x[start + k * n: start + (k + 1) * n]
        e = float(np.sum(seg * seg))
        if e <= 0.0:
            break
        levels.append(10.0 * math.log10(e))
    if len(levels) < 4:
        return 0.0
    t = np.arange(len(levels)) * (n / rate)
    slope = float(np.polyfit(t, np.array(levels), 1)[0])
    return max(0.0, -slope)


def preemphasis(x: np.ndarray, amount: float) -> np.ndarray:
    """Symmetric three-tap treble lift: y[n] = (1+2c) x[n] - c (x[n-1] + x[n+1]).
    Unity at DC, 1+4c at the Nyquist frequency. It offsets part of the dulling the
    four-point interpolation adds on playback."""
    if amount <= 0:
        return x
    y = (1.0 + 2.0 * amount) * x
    y[1:] -= amount * x[:-1]
    y[:-1] -= amount * x[1:]
    return y


def db(v: float) -> float:
    return 20.0 * math.log10(max(v, 1e-12))


def write_wav16(path: Path, pcm: np.ndarray, rate: int) -> None:
    """pcm: int16 array, mono (n,) or stereo (n, 2)."""
    path.parent.mkdir(parents=True, exist_ok=True)
    pcm = np.asarray(pcm, dtype="<i2")
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1 if pcm.ndim == 1 else pcm.shape[1])
        w.setsampwidth(2)
        w.setframerate(int(rate))
        w.writeframes(pcm.tobytes())
