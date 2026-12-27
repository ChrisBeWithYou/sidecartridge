# samplegen

Makes the sample data for the 16-bit sampler engine: from freely licensed recordings to
4-bit block data in `core/src/samples/`, with a manifest row and a saved licence text for
every sample, and a credit where one is due. The engine is `core/src/sc_sampler.c`.

The rule for what may ship is in `third_party/samples/README.md`: public domain (CC0 1.0)
or attribution alone (CC BY 3.0 or 4.0), stated by the source itself, with the proof kept.
The format of the data is in `FORMAT.md`.

## What is where

| Path | What |
|---|---|
| `fetch.py` | downloads originals and licence texts into the cache, applies the licence gate |
| `probe.py` | prints what an original is: format, onset, level over time, pitch, channel likeness |
| `own.py`, `own_note.c` | make the originals nobody recorded: notes of our own engines, and sections mixed from single players |
| `process.py` | original to shipped data; writes the C tables, the manifest and the notices |
| `verify.py` | checks the shipped data against the manifest, the notices and the format |
| `listen.py` | renders listening files from the shipped data |
| `test_codec.py` | tests of the codec, the loop rule and the interpolation table |
| `test_process.py` | tests of `process.py --check`, the loop search and `listen.py` |
| `sgcodec.py` | reference encoder, decoder and interpolation (the format's implementation) |
| `sgaudio.py` | reading, pitch and loop finding, resampling |
| `sgbank.py` | reads the generated C sources back |
| `sgcommon.py` | paths, hashes, the licence classes, the recipe and source list loaders |
| `sgcredits.py` | the credits: `CREDITS.md` and the credit strings of the bank |
| `ccheck/` | a C decoder written from `FORMAT.md`, to prove the page is enough |
| `third_party/samples/sources.toml` | the sources: our ids, class, credit duty, pinned revisions, the sentences required |
| `third_party/samples/recipe.toml` | every parameter of every zone; originals by SHA-256 |
| `third_party/samples/own.toml` | which public-domain notes our sections are mixed from, by SHA-256 |
| `third_party/samples/credits.toml` | creator and links of each credited source, as its owner writes them, and where its title stands in its saved text |
| `third_party/samples/manifest.json`, `MANIFEST.md` | generated: one row per shipped sample |
| `third_party/samples/CREDITS.md` | generated: the credits |
| `third_party/samples/licenses/` | generated: each used source's licence texts, byte for byte |
| `core/src/samples/` | generated: the data, its tables and the credit strings |

No file of ours names a maker or a product: a source is an id of ours and a pinned
revision, an original is a SHA-256 and a size. A source's title, as its owner writes it,
stands in two places only, both legal notices: the unmodified licence texts under
`licenses/` and the generated `CREDITS.md`. The creators' own names are also in
`credits.toml`, the input of that notice. The program (`sc_smp_credits.c`) names a creator
only where a licence requires credit; it holds no title, and no name from a credit given
by courtesy.

## Requirements

- Python 3.11 or later (for `tomllib`).
- `verify.py` and `sgbank.py`: the standard library only.
- `process.py`, `listen.py`, `probe.py`, `test_codec.py`, `test_process.py`: numpy.
- Originals in FLAC (about half of the sources): the `soundfile` package, which brings
  libsndfile. WAV originals are read with the standard `wave` module. Without `soundfile`
  the tools stop with a message; they never run an external program to decode audio.
- `fetch.py`: the standard library only (`urllib`).
- Nothing uses scipy.

The shipped data was made with Python 3.13.4, numpy 2.3.0, soundfile 0.14.0 (libsndfile
1.2.2). `manifest.json` records the versions (`tools`).

    python -m venv --system-site-packages build/samplegen-venv
    build/samplegen-venv/Scripts/python -m pip install numpy soundfile     # bin/ on Linux

## From an empty cache to the shipped data

The cache of originals is outside version control: `docs/private/sample-originals/` by
default, or `--cache DIR`, or the `SC_SAMPLE_CACHE` environment variable. Run Python with
`-I` (isolated mode) for everything that reads downloaded files.

    # 1. originals and licence texts (network; needs the private map, see below;
    #    some 260 originals with their licence texts, about 400 MB)
    python -I tools/samplegen/fetch.py

    # our own originals: notes of our engines and mixes of the ones just fetched
    python -I tools/samplegen/own.py --note build/win/tools/samplegen/Release/sc_own_note.exe

    # 2. the data, the manifest, the credits and the notices (no network; a few minutes)
    python -I tools/samplegen/process.py

    # 3. check it (no network; the first form needs only the standard library)
    python -I tools/samplegen/verify.py
    python -I tools/samplegen/verify.py --rebuild       # also remake everything and compare
    python -I tools/samplegen/test_codec.py
    python -I tools/samplegen/test_process.py

    # 4. the C side: compile the generated tables and a decoder written from FORMAT.md
    cmake -S tools/samplegen/ccheck -B build/samplegen-ccheck
    cmake --build build/samplegen-ccheck --config Release
    build/samplegen-ccheck/Release/sc_smp_ccheck > build/samplegen-ccheck/ccheck.txt
    python -I tools/samplegen/verify.py --ccheck build/samplegen-ccheck/ccheck.txt

    # 5. listen
    python -I tools/samplegen/listen.py --out build/listen/sampler-tooling

`sc_smp_ccheck` returns 0 only if every zone decodes and interpolates to the values in
`core/src/samples/sc_smp_check.h` and every instrument that carries a credit points at a
credit line that is there.

`verify.py` runs in ctest as `samples_verify` (the end of `tests/CMakeLists.txt`): with
the standard library alone, without the cache and without the network, so it passes from a
clean checkout. It takes a few seconds. The test is added only when CMake finds Python
3.11 or later, and never in a cross build: the handheld job runs its tests under an
emulator and must not depend on an interpreter of the build machine. The checks that need
the originals (`--cache`, `--rebuild`) and the C check stay commands to run by hand.

    ctest --test-dir build/win -C Release -R samples_verify --output-on-failure

### The private map

`sources.toml` and `recipe.toml` say what is used without naming it: a source is an id and
a commit, an original is a SHA-256. The addresses are in a file that is not in the
repository, `paths.json`, beside the cache (`docs/private/sample-originals/paths.json` by
default; `--paths FILE` or the `SC_SAMPLE_PATHS` environment variable for another place):

    { "sources": { "<source id>": {
        "name": "...", "repo": "...",            what the source is called and where it is
        "base_url": "https://.../<commit>/",     files are fetched from here, by path
        "licence_urls": { "LICENSE": "https://...", "maker-page.html": "https://..." },
        "files": { "<sha256>": { "path": "folder/file.wav", "size": 123456 } } } } }

`fetch.py` reads it to turn a hash into an address, and checks what comes back against the
hash. `fetch.py --add SOURCE PATH...` fetches new files by path, writes their hashes into
the map and prints them, ready for a recipe. `process.py` also leaves
`shipped-originals.json` in the cache: which original, by name, each shipped zone is.

**Without the private map** everything is still recoverable, because the hashes are public:

1. `third_party/samples/licenses/<source>/` holds the source's own readme, which says what
   it is called; a credited source's address is in `CREDITS.md`.
2. Get that source at the commit in `sources.toml`.
3. `python -I tools/samplegen/fetch.py --from-clone SOURCE DIR` checks that the checkout's
   licence file and readme are byte for byte the ones kept in `licenses/<source>/`, runs
   the licence gate on them (a maker's web page is not in a checkout, so what was read
   there is left out, and the log says so), hashes the checkout's audio files and copies
   the ones the recipe wants into the cache, whatever they are called. No network, no map.

### What fetch.py does, and the licence gate

For each source in `sources.toml` that the recipe uses:

1. It fetches the source's licence files as they are on the source (the licence file and
   readme of the pinned revision, and the maker's page where the plain sentence is there)
   and saves them unchanged under `<cache>/<source>/licence/`.
2. **Gate.** On the text just fetched (HTML is reduced to its visible text first):
   - the source's `class` must be one the rule accepts: `cc0`, `cc-by-3.0` or `cc-by-4.0`
     (the loader refuses any other, and a `credit` that does not fit the class);
   - every `require` string of every licence file must be there, and the `quote` sentence
     must be in `quote_file`;
   - a text that travels with the samples (`ship = true`) must name the class's licence;
   - no text read, shipped or not, may carry a word of a condition the rule refuses (non-commercial,
     no-derivatives, share-alike, GPL; the list is `FORBIDDEN` in `sgcommon.py`).

   A source that fails gets no audio, and `process.py` refuses a source whose log does not
   say the gate passed. A source marked `held` is not fetched or processed at all without
   `--include-held` / `--allow-held`, and `--allow-held` refuses to write into the
   repository.
3. It fetches the wanted files one by one from the pinned revision (a commit id in the
   address, never a branch), refusing large-file pointers and anything whose SHA-256 is not
   the one asked for.
4. It writes `<cache>/<source>/fetch-log.json`: address, date (UTC) and size of every
   file, keyed by SHA-256, and what the gate found.

Requests are plain HTTPS GETs with the client name `sample-fetch/1.0` and nothing else.
Downloads are treated as data: each source has its own folder, nothing downloaded is
unpacked or run, and audio is parsed by `wave` or libsndfile only.

The gate is a text check, not a judgement. Whether a source belongs in `sources.toml` at
all, and in which class, is decided by a person reading its licence; the gate then makes
sure the text that decision rested on is still what the source says, and that nothing in
it contradicts the class.

### Credits

`process.py` writes the credits; nobody types them. For each source whose `credit` is
`required` (an attribution licence) or `courtesy` (public domain, but the maker asks):

- `third_party/samples/CREDITS.md`, the legal notice: title, creator, where the material
  is, the licence and a link to it, what was changed (worked out from the manifest rows),
  and the source's own words asking for credit, cut from its saved text;
- `core/src/samples/sc_smp_credits.c`: one short string per source whose licence
  **requires** credit, on one pattern: `Samples by <creator>. Licence: <name> (<link>).
  Full credit: CREDITS.md, shipped with the app.` A source credited by courtesy has no
  string: its credit is in `CREDITS.md` alone, so that no maker's name is in the program
  without a legal duty. In the instrument table each instrument has a `credit` flag
  (`none`, `courtesy`, `required`) and a `credit_index`, which is a string's index only
  when the flag is `required` and `SC_SMP_NO_CREDIT` otherwise.

The names and links come from `third_party/samples/credits.toml`, copied from the sources.

**Titles.** A source's title is its owner's wording and may name a maker or a model, which
no file of ours may. So a title is never typed: `credits.toml` says where it stands in the
source's saved text (`title_file`, `title_line`, the SHA-256 of that line in
`title_sha256`, and a leading list or heading mark to drop in `title_strip`), and the
generator copies it from there into `CREDITS.md` and nowhere else. If the saved text
changes, the hash no longer fits and the build stops. `title = "..."` in `credits.toml` is
accepted only for a source whose saved texts do not hold its title on one line; none needs
it today, and `verify.py` prints a note when one does.

`verify.py` regenerates both outputs and compares. It also fails when a title, or any word
of a title that is not a word of our own names (instrument names and ids, source ids), is
found in the generated C under `core/src/samples` or in any other file of
`tools/samplegen` and `third_party/samples` outside `CREDITS.md` and `licenses/`. Its
messages say which file and which word by number, never the word.

### What process.py does to one zone

1. Finds the original in the cache by the hash the recipe gives (`orig`) and checks it.
2. Channel: `left`, `right` or `mix`. Left is the default because several stereo originals
   have channels that partly cancel when summed.
3. High-pass (two poles, `hp` Hz), then the onset: the first sample within `onset_db` of the
   peak, less `preroll_ms`.
4. Looped zones (`sustain`, `decay`):
   - pitch near the root key by autocorrelation at `loop_at`, refined over many periods;
   - loop search: for several starts around `loop_at`, the length near `loop_len` at which
     the signal best matches itself, kept to whole numbers of periods (`loop_periods =
     "whole"`) so a strong octave partial cannot pull it to half a period;
   - the loop start slides, within one period, to the quietest 16 samples (`quiet_start`),
     because the loop's first block is coded without prediction (`FORMAT.md`, section 5);
   - **tuning to the loop**: the resampling ratio is chosen so that the loop is exactly
     `16 * k` samples, and the origin so that the loop starts on a block boundary. The zone's
     rate is then set so that the loop's periods sound at the root key: the recording's
     own mistuning ends up in `rate_q16`, not in the data. With `tune_by = "pitch"` the rate
     follows the pitch measured over a few periods instead (stiff strings, whose loop pitch
     is not quite the note's), and with `tune_by = "mean"` the mean of the pitch read at
     24 places across the loop (vibrato and sections of players, whose pitch moves);
   - band-limited resampling (Kaiser-windowed sinc, 24 zero crossings a side, cutoff at
     `bandwidth` of the lower Nyquist);
   - the loop is levelled: a gain ramp across it so that its end is as loud as its start
     (a decaying tail would otherwise step up at every wrap), then the loop's end is
     crossfaded into the material before the loop start over `xfade` seconds, which makes
     the wrap continuous. Only real material is blended, and only where it matches; the
     match is reported. For `decay` zones the rate at which the original was dying is
     kept as a hint for the envelope.
5. One-shots: cut at `len`, faded over `fade`; `tune = true` measures the pitch and folds
   it into the rate.
6. Optional treble lift (`preemph`), then gain to a peak of `peak`.
7. Encode, decode again, and measure: SNR over the zone and over the loop, the error of the
   loop's first block, the step and kink at the wrap, loop exactness.

Recipe parameters (defaults in `process.py`, `DEFAULTS`):

| Parameter | Meaning |
|---|---|
| `source`, `orig` | the source's id (one per instrument) and the SHA-256 of the original |
| `root` | MIDI key the zone is tuned to; names the zone (`<instrument>_<note>`) |
| `slot` | kits: names the zone (`<instrument>_<slot>`); slots are numbered in recipe order |
| `kind` | `sustain`, `decay`, `oneshot`; the instrument's kind unless given (`kit` means one-shots) |
| `range` | instrument: lowest and highest key served; zones split halfway between roots |
| `rate` | wanted rate, 16000..32000; the real rate lands within about a percent of it |
| `channel`, `hp`, `onset_db`, `preroll_ms`, `skip` | channel, high-pass, onset threshold, lead-in kept, seconds dropped |
| `bandwidth`, `preemph`, `peak` | resampler cutoff, treble lift (0..0.5), normalised peak |
| `loop_at`, `loop_len`, `loop_tol` | where the loop is looked for, how long, and how far the length may stray |
| `loop_spread`, `loop_steps` | how far either side of `loop_at` starts are tried, and how many |
| `loop_periods` | `whole` or `free` (vibrato and beating reeds have no single period) |
| `xfade`, `xfade_curve` | crossfade length; `linear` when the ends are alike, `power` for noise-like material, `matched` for a section of players (scaled to how alike the ends are, so the level holds) |
| `quiet_start` | slide the loop start to a quiet block |
| `pitch_window`, `pitch_octave` | search width in semitones; octave offset at which the period is measured |
| `tune_by` | `loop` (the loop's own pitch), `pitch` (over a few periods at the loop point) or `mean` (the mean across the loop, for vibrato and sections) |
| `len`, `fade` | one-shots: length and fade-out |
| `tune`, `tune_at`, `tune_span` | one-shots: measure the pitch, where, and over how long |

`process.py --only ZONE_OR_INSTRUMENT ...` measures without writing; `--measure` does the
whole recipe without writing; `--check` builds in memory and compares with the committed
files. A line of its report:

    cello_a2  6597 B  16104.0 Hz  snr 36.7 loop 36.6  L 2928/20  match 0.992 lvl +0.0 tune -9.5c ...

bytes, the zone's rate, SNR of the zone and of the loop in dB, loop length in samples and
periods, likeness of the loop's two ends, level change across the loop, how far the original
was from its key, then the seam and tick figures, `ok` for an exact loop, and any warnings.

### Repeatability

The same recipe and the same originals give the same bytes on the machine that made
them, and `verify.py --rebuild` proves it there. The encoder and decoder are integer code and
repeat everywhere. The steps before them (resampling, correlation) are double-precision
numpy, so another numpy build could in principle round a sample differently and change a few
bytes. That is why the data is committed and hashed: the committed bytes are the product,
and a rebuild elsewhere is a check, not a build step. Download dates and library versions in
the manifest are ignored by `--check`.

## Where the data lives, and why

Generated C tables under `core/src/samples/`, committed:

- `sc_smp_bank.h`: the zone and instrument types, the ids, the sizes.
- `sc_smp_bank.c`: the zone table, the instrument table and the interpolation table.
- `sc_smp_credits.c`: the program's credit strings, one per source whose licence requires
  credit (creator, licence, and the name of the file with the full credit; no title).
- `sc_smp_data.h` and one `sc_smp_<instrument>.c` per instrument: the bytes, one block per
  line.
- `sc_smp_check.h`: what a correct decoder gets for every zone, for a test.

Why tables in the core and not a pack file loaded by the platform:

- The core does no file I/O and no allocation. Tables linked into `sc_core` reach every
  client (the app, `sc_render`, the print worker, the tests) with no loader, no path and
  no way to be missing or stale.
- The repository already commits generated tables so that every build plays the same
  bits; this follows the same convention.
- On the handheld, constant data is mapped from the executable and paged in when touched;
  it costs no heap, and zones that are never played are never read.
- One file per instrument keeps a change to one instrument out of the others' diffs.
- The price is repository size: about 4.1 MB of text for 1.14 MB of data, and it grows with
  each revision of the data. If the set grows several times over, a pack file would be the
  thing to revisit.

They are not in `core/CMakeLists.txt` yet. That is the engine author's first step.

## For the engine author

**First steps.** Add `src/samples/sc_smp_bank.c`, `sc_smp_credits.c` and the
`src/samples/sc_smp_*.c` data files to `core/CMakeLists.txt`. Lift the decoder from `ccheck/ccheck.c` (it was written from
`FORMAT.md` and is checked on MSVC and GCC, x86-64 and aarch64). Write `tests/test_smp.c`
first: decode every zone and compare with `sc_smp_check.h`; it is the same check
`sc_smp_ccheck` makes.

**Voice state.** A voice can decode as it plays; nothing needs unpacking beforehand.
It needs:

- the zone (index or pointer);
- the position: whole sample index (32 bits) and a 16-bit fraction, or one 64-bit number
  (a single 32-bit Q16 number reaches only 65,535 samples; the longest zone today is
  49,232);
- the step in 1/65536 sample, set at note-on (and at modulation ticks);
- the four samples around the position (`s[i-1] .. s[i+2]`), as a small window;
- the decoder: index of the next sample to decode (block = index / 16, value = index % 16)
  and the two history samples `h1`, `h2`;
- the envelope and whatever else the engine adds.

That is about 40 bytes, far inside `SC_VOICE_STATE_MAX`. Per output frame: advance the
position; for each whole sample passed, shift the window and decode one more value (one
table look-up, two multiplies, a shift, a clamp); then four multiplies for the interpolation.
When the decoder reaches the end of a looped zone it continues at `16 * loop_block` with
its history as it is; for a one-shot it feeds zeros, and the voice is over when the window is
empty. The decoder runs two samples ahead of the position.

**Zones from pitch and velocity.** Find the zone whose `key_lo..key_hi` holds the pitch (at
most eight per instrument, in rising order; outside the range use the first or last). The
step is `rate_q16 * 2^((pitch - root_key) / 12) / engine_rate`. Use an integer table of
twelve semitone ratios and shift by octaves, so the step is the same number on every
platform. There is one velocity layer in this set: velocity is level, and may also drive the
envelope's attack or a tone control, but it never picks a different sample. All zones are
normalised to the same peak, so balance zones and instruments in the patch.

**Kits.** On a drums seat the pitch is a drum voice id. `dry_kit` slots 0 to 8 are in the
order of the core's drum voices 0 to 8 (kick, snare, cross-stick, closed hat, open hat,
pedal hat, ride, crash, low tom). There are two toms: slot 9 is the high tom. Play the mid
tom from slot 9 a few semitones down and the floor tom from slot 8 a few semitones down,
or add zones. An open hat should be cut by a closed or pedal hat, as on the other engines.
`hand_perc` is a second kit for styles that want it.

**Envelopes.** `SC_SMP_SUSTAIN` zones hold for ever; give them attack, sustain and release.
`SC_SMP_DECAY` zones are looped on a levelled tail, so without an envelope they ring for
ever: start a decay when the position first reaches the loop (`16 * loop_block` samples in)
at about `decay_cb_s / 10` dB per second, or the nearest step of a stepped envelope. Zones
of a decay instrument without a loop just end. Count envelope time from note-on in fixed
ticks, as the other engines do.

**Loops and exact repeats.** Nothing about a sample loop needs lining up with the bar:
it runs at its own length for as long as the note is held. What makes a song loop repeat
exactly is that a note's output depends only on its own note-on:

- start every note at position 0, fraction 0, history 0, window empty;
- wrap by subtracting the loop length from the position and keeping the fraction and the
  window of four samples as they are; never reset the fraction or re-derive the position
  from a float;
- compute the step with integers, and move pitch modulation on a tick counted from
  note-on;
- read nothing from the voice's previous note.

The loop rule of the format (the loop's first block uses no prediction) means a loop decodes
to the same samples on every pass, so a long note does not drift, and a voice stolen and
restarted gives the same samples as a fresh one.

**Sound.** The interpolation is a soft low-pass by design; rates are 16 to 32 kHz, so there
is nothing above 7 to 15 kHz in the data. At notes well above a zone's root the playback
aliases a little, as these samplers do. The shared echo and any era filtering are the
engine's.

**Credits.** Each instrument has `credit` (`SC_SMP_CREDIT_NONE`, `_COURTESY` or
`_REQUIRED`) and `credit_index`. Only `_REQUIRED` has a string: there `credit_index` is an
index into `sc_smp_credits`; for `_NONE` and `_COURTESY` it is `SC_SMP_NO_CREDIT`, so test
the index (or the flag) before reading the table. The engine does nothing with them while
playing. They are there so that the app can say which sounds of a band carry a credit, and
so that a print can be given the credit lines of the sounds in it (a text file beside the
WAV, say): for `_REQUIRED` the licence asks that the credit travel with the recording. For
`_COURTESY` the app has nothing to print but can point at `CREDITS.md`, where that credit
is. Several instruments can share one line. The strings are ASCII, under 200 characters each: the
creator, the licence with its link, and "Full credit: CREDITS.md, shipped with the app."
They hold no title, on purpose (see Credits above). That sentence is a promise the
packaging has to keep: **the app's package must carry `third_party/samples/CREDITS.md` as
`CREDITS.md`, and the `licenses/` folder beside it**, from the first build that links the
bank. Nothing packages them yet.

**Memory and CPU.** 1,139,688 bytes of constant data, about 4 KB of tables, 1 KB of
interpolation table and under 1 KB of credit strings; no RAM beyond the voice state. A voice costs a handful of integer
operations per decoded sample and four multiplies per output frame, well under an FM voice.

**What this set does not have.** One velocity layer, no round robins, no release samples,
mono only. No tine electric piano: the one source found for it is held (see
`third_party/samples/README.md`). No timpani: the hits in the orchestral source have no
pitch that could be measured with any confidence. The string section's loops are slices
of many players, 0.8 to 1 second long, whose ends are only partly alike; expect to hear
the slice come round on a long held chord, and lean on the ensemble effect.
