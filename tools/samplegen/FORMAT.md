# Sample block format

This is the format of the sample data under `core/src/samples/`, for the 16-bit sampler
engine. It is a format of our own, in the manner of the S-DSP family's sample coding:
short looped samples stored as 4-bit steps in blocks of 16, a small prediction filter chosen
per block, and four-point interpolation with a bell-shaped kernel on playback. It is not
meant to be bit-compatible with any chip, and section 8 lists where it differs on purpose.

`sgcodec.py` is the reference implementation. Everything a decoder does is integer
arithmetic, so a decoder written from this page gives the same numbers: `ccheck/ccheck.c` is
one, written from this text, and `verify.py --ccheck` compares it with the reference over
every shipped zone.

All arithmetic below is on signed integers of at least 32 bits. `floor(x / 2^n)` rounds
towards minus infinity. In C that is `x >> n` only where the compiler shifts negative
numbers arithmetically; C leaves this to the implementation, so either assert it once
(`(-1 >> 1) == -1`) or use a helper that divides.

## 1. A zone

A zone is one recorded note or hit: `blocks` blocks of 9 bytes, stored back to back. A block
holds 16 samples, so a zone is `16 * blocks` samples of signed 16-bit audio once decoded.
Nothing else is stored with the bytes; a zone's length, loop point, rate and key range are in
the zone table (section 6).

## 2. A block

    byte 0      header
    bytes 1..8  sixteen 4-bit values, two per byte, the first of each pair in the high half

Header, most significant bit first:

    bits 7..4   shift    0..12 (13, 14 and 15 are reserved and never written)
    bits 3..2   filter   0..3
    bit  1      loop     set only together with end: after this block, go on at the loop block
    bit  0      end      set on the last block of the zone and on no other

A 4-bit value `n` is read as signed, -8..7: values 8..15 mean `n - 16`.

## 3. Decoding

The decoder keeps the two samples before the current one: `h1` (the one just before) and
`h2`. Both are 0 when a note starts. For each of the 16 values of a block, in order:

    p = floor((a * h1 + b * h2) / 64)
    s = clamp(p + n * 2^shift, -32768, 32767)
    h2 = h1
    h1 = s

`s` is the next sample. The pair `(a, b)` comes from the block's filter:

| filter | a | b | as fractions |
|---|---|---|---|
| 0 | 0 | 0 | no prediction: the block is plain 4-bit PCM at its shift |
| 1 | 60 | 0 | 15/16 of the sample before |
| 2 | 122 | -60 | 61/32 and -15/16 |
| 3 | 115 | -52 | 115/64 and -13/16 |

In C, with `floor_shift(v, n)` meaning `floor(v / 2^n)`:

```c
static const int32_t filters[4][2] = { { 0, 0 }, { 60, 0 }, { 122, -60 }, { 115, -52 } };

/* h[0] is the sample before, h[1] the one before that. */
void decode_block(const uint8_t *block, int32_t h[2], int16_t out[16])
{
    int shift = block[0] >> 4;
    const int32_t *f = filters[(block[0] >> 2) & 3];
    for (int i = 0; i < 16; i++) {
        int32_t n = (i & 1) ? (block[1 + i / 2] & 15) : (block[1 + i / 2] >> 4);
        if (n >= 8) n -= 16;
        int32_t s = floor_shift(f[0] * h[0] + f[1] * h[1], 6) + n * ((int32_t)1 << shift);
        if (s > 32767) s = 32767;
        if (s < -32768) s = -32768;
        out[i] = (int16_t)s;
        h[1] = h[0];
        h[0] = s;
    }
}
```

The largest intermediate value is under 2^23, so 32 bits are plenty. History is carried from
one block to the next, and across the jump from the end block back to the loop block.

## 4. End and loop

The last block of every zone has the end flag. If it also has the loop flag, the zone is
looped: after its last sample comes the first sample of block `loop_block` (from the zone
table), and so on for ever. If it has not, the zone is a one-shot and is silent after its last
sample. The loop flag and the table always agree (`loop_block` is `SC_SMP_NO_LOOP` exactly
when the flag is clear); `verify.py` checks it.

A loop therefore starts on a block boundary and is a whole number of blocks long:
`16 * (blocks - loop_block)` samples.

## 5. The loop rule

**The block at `loop_block` always uses filter 0.**

A block with filter 0 ignores the history, so it decodes to the same 16 samples whether it is
reached from the block before it (the first time) or from the end block (every later time).
The blocks after it see the same history either way, so the whole loop decodes to the same
samples on every pass, exactly. A decoder may rely on it: a loop can be decoded once, or
decoded again on every pass, with the same result, and a position inside a looped zone is a
pure function of the time since the note began.

The encoder enforces the rule (`encode(pcm, loop_block)` tries only filter 0 for that block),
`test_codec.py` proves it on made-up signals and shows that data coded without the rule does
not have the property, and `verify.py` decodes three passes of every shipped loop block by
block and compares them.

The cost is that those 16 samples are coded as plain 4-bit PCM, more coarsely than their
neighbours. `process.py` keeps it small by sliding the loop start, within one period, to the
quietest 16 samples it can find, and reports what is left for every zone as
`first_loop_block_error_db`: the level of the coding error in that block against the level of
the loop.

## 6. The zone table

`sc_smp_bank.h` declares it; `sc_smp_bank.c` holds it.

```c
typedef struct sc_smp_zone {
    const uint8_t *data;   /* blocks * 9 bytes */
    uint32_t blocks;
    uint32_t loop_block;   /* first block of the loop, or SC_SMP_NO_LOOP */
    uint32_t rate_q16;     /* Hz * 65536: the rate at which the data sounds at root_key */
    uint8_t  root_key;     /* MIDI key */
    uint8_t  key_lo;       /* keys served; in a kit both are the hit's index */
    uint8_t  key_hi;
    uint8_t  pad;
    int16_t  decay_cb_s;   /* how fast the note dies from the loop on, 0.1 dB/s; 0 = held */
    int16_t  level_cb;     /* what to add so the zones of an instrument are equally loud, 0.1 dB */
} sc_smp_zone;
```

- `rate_q16`: played at this many samples per second (a 16.16 fixed-point number of hertz),
  the zone sounds at `root_key` in equal temperament, A4 = 440 Hz (key 69). Rates are not
  round numbers: the tuning of each recording is folded into its rate, and the rate is chosen
  so that the loop holds a whole number of periods in a whole number of blocks. They lie
  between about 16 and 32 kHz.
- `key_lo..key_hi`: the keys the zone serves. Inside an instrument the zones are in rising
  order and their ranges meet without gaps or overlaps. The first zone's `key_lo` and the last
  zone's `key_hi` are the range the instrument was prepared for; an engine may play beyond
  them with the nearest zone.
- `decay_cb_s`: for an instrument that dies away (a plucked or struck one), the loop is cut
  from the dying tail and levelled so that it can repeat. This is how fast the envelope has to
  carry the decay on, in tenths of a decibel per second: what was measured at the loop, with
  the readings of an instrument's zones smoothed along the keyboard (a beating string can
  measure nothing, or double). The manifest keeps the reading itself. 0 for held instruments
  and one-shots.
- `level_cb`: all zones are normalised to the same peak (0.89 of full scale), so a spiky note
  is softer than a round one. This is what to add, in tenths of a decibel, so that the zones of
  an instrument are equally loud over their first third of a second; -60 to 60, 0 in a kit.

```c
typedef struct sc_smp_instrument {
    const char *name;
    uint16_t first_zone;   /* index into sc_smp_zones, zones in rising key order */
    uint8_t  zone_count;
    uint8_t  kind;         /* SC_SMP_SUSTAIN, _DECAY, _KIT or _ONESHOT */
    uint8_t  credit;       /* SC_SMP_CREDIT_NONE, _COURTESY or _REQUIRED */
    uint8_t  credit_index; /* index into sc_smp_credits when credit is REQUIRED,
                            * SC_SMP_NO_CREDIT otherwise */
    uint8_t  pad[2];
} sc_smp_instrument;

extern const char *const sc_smp_credits[SC_SMP_CREDIT_COUNT];
```

- `SC_SMP_SUSTAIN`: every zone is looped and holds for as long as the note.
- `SC_SMP_DECAY`: a zone is either looped on a levelled tail (see `decay_cb_s`) or, where the
  sound is over within a second, a one-shot without a loop. Check `loop_block` per zone.
- `SC_SMP_ONESHOT`: every zone plays once to its end, at the pitch of its key.
- `SC_SMP_KIT`: every zone is a one-shot hit; zone `first_zone + i` is slot `i`, and
  `key_lo == key_hi == i`. `root_key` is 60 and means nothing more than "this rate is the
  recorded pitch".

- `credit`: what the instrument's samples ask of whoever passes them, or a recording made
  with them, on. `SC_SMP_CREDIT_NONE` (0): public domain, nothing asked. `SC_SMP_CREDIT_COURTESY`
  (1): public domain, the maker asks for credit. `SC_SMP_CREDIT_REQUIRED` (2): an attribution
  licence; the credit must be given. All zones of an instrument come from one source, so
  the flag holds for every note of it.
- `credit_index`: which entry of `sc_smp_credits` is this instrument's credit line when
  `credit` is `SC_SMP_CREDIT_REQUIRED`; `SC_SMP_NO_CREDIT` (255) when it is
  `SC_SMP_CREDIT_NONE` or `SC_SMP_CREDIT_COURTESY`. Several instruments may share a line.
  `sc_smp_credits` (in `sc_smp_credits.c`) has `SC_SMP_CREDIT_COUNT` strings of plain
  ASCII, one per source whose licence requires credit, all on one pattern: `Samples by
  <creator>. Licence: <name> (<link>). Full credit: CREDITS.md, shipped with the app.`
  (With no such source the table has one empty string, so the array is never empty.) The
  full credit (title, where the material is, what was changed) is in
  `third_party/samples/CREDITS.md` only, and so is every credit given by courtesy; no
  title of a source and no name from a courtesy credit is in the generated C.
  Playback never reads these; they are for showing and for writing beside a print.

`sc_smp_instrument_id` and `sc_smp_zone_id` enumerate both tables in order. New instruments
are added at the end, so an id keeps its number.

## 7. Playback

### Position and step

A voice has a position in the zone as a fixed-point number of samples with 16 fractional bits.
It starts at 0. Each output frame it advances by

    step = rate_q16 * 2^((key - root_key) / 12) / output_rate        (in 1/65536 sample)

rounded to an integer once per note (or per modulation tick). In a looped zone the position
runs on past the end (`16 * blocks` samples), and each sample read around it is folded back
into the loop on its own, by the edge rules below. A voice may take the loop length off its
position instead, keeping the fraction, but only if it carries the sample behind the position
across the wrap: after a wrap, the sample before `loop_start` is the zone's last one. Only
when the loop is first entered is it the sample that stands before the loop in the data.

### Interpolation

With `i` the whole part of the position and `ph` the top 8 bits of its fraction (0..255), the
output is

    out = floor((K[256 + ph] * s[i-1] + K[ph] * s[i] + K[256 - ph] * s[i+1] + K[512 - ph] * s[i+2]) / 2048)

clamped to 16 bits. `s[k]` is decoded sample `k`, with these edges:

- `k < 0` (before the start of the note): 0.
- `k` at or past the end of a one-shot: 0.
- `k` at or past the end of a looped zone: the sample at `loop_start + (k - loop_start) mod
  loop_length`, with `loop_start = 16 * loop_block`.

Note the taps: one sample behind the position and two ahead. A decoder that works block by
block has to stay two samples ahead of the position.

### The kernel

`K` has 513 entries, `K[j]` being the weight of a sample `j/256` of a sample away, for
distances 0 to 2. It is a bell curve brought down to exactly zero at a distance of 2:

    g(d)  = exp(-a * d * d) - exp(-4 * a)          with a = 1.25
    S     = 2048 / (g(0) + 2 * g(1))
    K[j]  = floor(S * g(j / 256) + 0.5)            for j = 0..511
    K[512] = 0

`S` makes `K[0] + 2 * K[256]` come to 2048, so a position exactly on a sample with equal
neighbours gives that value back. The table is generated by this formula
(`sgcodec.make_kernel`) and written into `sc_smp_bank.c` as `sc_smp_kernel[513]`; nothing is
copied from anywhere. Check values: `K[0] = 1310`, `K[256] = 369`, `K[512] = 0`, the table
never rises, and the SHA-256 of its 513 entries as little-endian 16-bit values is in
`manifest.json` (`tools.kernel_sha256`). Over the 256 phases the four weights add up to
between 2048 and 2054, so the gain is flat within 0.03 dB and never under one.

The kernel is a low-pass on purpose. Even at a position exactly on a sample the output is
`(369 * s[i-1] + 1310 * s[i] + 369 * s[i+1]) / 2048`, which rolls the top octave off gently.
That softness is part of the sound of this kind of sampler; `process.py` has an optional
treble lift (`preemph`) for a zone that needs some of it back.

The sum of four weights times a full-scale sample stays under 2^31, so the accumulation fits
in 32 bits.

## 8. Where this differs from the chip family it resembles

- The step is `n * 2^shift` in full; nothing is halved, and samples and history are full
  16-bit values that clamp. There is no 15-bit wrap-around.
- Shifts 13 to 15 are reserved, and decoders may refuse them.
- The filter coefficients are the classic four, written as numerators over 64 with one
  rounding rule (floor) for all of them.
- The loop point is in the zone table as a block index, not in a directory beside the data.
- The loop block must use filter 0 (section 5); the classic formats leave that to the encoder.
- The kernel is our own formula, not a copy of any table, and so its numbers differ from any
  chip's.
- Envelopes, pitch modulation, noise and echo are not part of this format. They belong to
  the engine.

## 9. The encoder

Not needed to decode, but it defines what the shipped bytes are. For each block in order, with
the decoder's history carried along, `encode` tries every pair of shift (0..12) and filter
(0..3, or only 0 for the loop block): each value is the difference from the prediction, rounded
to the nearest step (`floor((d + 2^shift / 2) / 2^shift)`), clamped to -8..7, and decoded again
at once so the next prediction is the decoder's own. The pair with the smallest sum of squared
errors over the 16 samples wins; a tie goes to the lower shift, then the lower filter. The
choice is greedy, block by block.

## 10. Checking a decoder

`core/src/samples/sc_smp_check.h` holds, for every zone, what a correct decoder gets: a hash
of its decoded samples (history 0 at the start) and a hash of `SC_SMP_CHECK_FRAMES` frames
played from position 0 at a step of `SC_SMP_CHECK_STEP_Q16` with the interpolation of section
7. The hash is FNV-1a, 64-bit, over each 16-bit value's low byte then high byte. A test in C
needs nothing else. `verify.py` checks that the header's values are the reference's.

`ccheck/ccheck.c` is such a test, standing alone:

    cmake -S tools/samplegen/ccheck -B build/samplegen-ccheck
    cmake --build build/samplegen-ccheck --config Release
    build/samplegen-ccheck/Release/sc_smp_ccheck > build/samplegen-ccheck/ccheck.txt
    python tools/samplegen/verify.py --ccheck build/samplegen-ccheck/ccheck.txt

(with a single-configuration generator the program is `build/samplegen-ccheck/sc_smp_ccheck`).
It returns 0 when every zone matches the header, and prints one line per zone that
`verify.py --ccheck` compares with the reference once more.
