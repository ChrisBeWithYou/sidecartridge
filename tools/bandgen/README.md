# bandgen

Generates `core/src/band_tables.c` and `core/src/band_tables.h` (const band data:
comp patterns, bass figures, drum grooves, progressions, style presets, arrangement recipes,
rhythm cells, timing lean, small lookup tables) from the scrubbed band data in JSON.

The generated files are committed. The JSON inputs are private and not tracked; the
normal build never runs this tool and does not need them.

Run by hand when the data changes (Python 3.9+, standard library only):

```
python tools/bandgen/gen_band_tables.py --in <folder with the scrubbed JSON tables>
python tools/brandcheck/brandcheck.py core/src/band_tables.c core/src/band_tables.h
```

The drummer's second stage (more feels per style, their grooves, density tiers) comes from two
more files, `feels.json` and `fills.json`:

```
python tools/bandgen/gen_band_tables.py --in <scrubbed tables> --feels <folder with the two files>
```

Always pass `--feels` when you regenerate the committed tables: without it the tool writes the
first stage only. What the second stage adds goes after the older entries, because songs store
indexes. `drum_feels.py` expands the limb cells and refuses what a drummer cannot play (two hands,
two feet, hat or ride, 16ths at the feel's highest tempo, kicks in a row, anchors without a bass
note, moves and fills that break a rule). It also lists feels of one style that share both chords and
bass: without the drummer they are the same music.

In `feels.json`, `"default"` in a style names the feel it starts with, and `"defaultNext"` the one it
starts with when `sc_song.drums_next` is on: changing a style's default is that one entry and a run
of the tool. Fields that end in `Next` are parts for that switch and change nothing while it is off.
`"hold": true` keeps a style's last feel out of the tables' feel list. The bare tier needs no data.

`--check` validates and prints the summary without writing, with `--feels` also what every limb
plays per groove and tier. After regenerating,
update the expected counts at the top of `tests/test_band_tables.c` if the summary
changed, and rebuild: that test checks the tables' invariants.

`python tools/bandgen/test_drum_feels.py` tests the checks themselves on made-up data; it needs no
private files and also runs with `ctest` where Python is found.

`gen_voicing_vectors.py` writes the reference data for `tests/test_band_voicing.c` to
`tests/vectors/voicing_vectors.inc` (also committed, inputs also private):

```
python tools/bandgen/gen_voicing_vectors.py --in <folder with vectors/ and scrubbed/>
```

`gen_timing_vectors.py` does the same for `test_band_timeline`, `test_band_feel` and
`test_band_bass` (`timeline_vectors.inc`, `feel_vectors.inc`, `bass_vectors.inc`):

```
python tools/bandgen/gen_timing_vectors.py --in <folder with vectors/>
```

`gen_drum_vectors.py` does the same for `test_band_drums` (`drum_vectors.inc`):

```
python tools/bandgen/gen_drum_vectors.py --in <folder with vectors/ and scrubbed/>
```

`gen_comp_vectors.py` does the same for `test_band_comp` (`comp_vectors.inc`):

```
python tools/bandgen/gen_comp_vectors.py --in <folder with vectors/>
```

## Styles added later

The first 31 styles are spread over the files above. A later one is a single file, `ID.json`, in a
folder with an `order.txt`; `new_styles.py` states what is in it. Its patterns, feels and grooves are
appended to the tables with `--styles <folder>`, and `core/src/band_new_styles.h` (generated, committed)
holds the rest as macros, which the hand-written tables end with: fullness, effect amounts, width,
the measured loudness of new patterns and what another take may change in them. Its sounds are in the
same file; its progressions are a text file as below. `regen_styles.py` runs all the
generators in order, measures patterns that have no loudness yet, and updates the expected counts.
Beside that folder, `feels/ID.json` says what single feels change of a style's sounds and effect
amounts, and can give one of the first styles another feel at the end of its list, with
`feels/ID.txt` for progressions that play it (`core/src/band/band_looks.h` reads the result):

```
python tools/bandgen/regen_styles.py --private <folder with the private data> --build build/win
```

`sc_loudness STYLE` is the measuring tool. A groove with `"plain": true` is the style's plain
drummer (`sc_song_plain_drummer()`).

A style may write fills for its grooves, a pool `"fills"` that a groove names some of. `written_fills.py`
states what is in one and refuses what cannot be played beside the groove. They are played in songs with
`sc_song.own_fills` (`sc_render --style-fills`); elsewhere, and in a groove without any, the general ones are.
A groove that another style plays too may name none: the style gets a copy of it, and a feel with a recipe
says `"insteadOf": "OLD"` beside its new `"drums"`. The copy needs the old one's moves in `band_takes.c`, or
the takes change. In a `roll`, `f` is a flam: a soft stroke 25 ms before the hit, which stays on its step.

`same_sound.py` proves that the styles there were before still sound the same: `record` hashes some
4800 renders and prints with the `sc_render` of the old commit, `check` compares a new one with them.
`record --fills` makes a list of its own of what the drummer does by himself and when he is asked; `--also` and
`--except` are for a change that is meant for some styles only.

## Progressions of the styles

`gen_style_progs.py` writes the set each style has of its own, from one text file per style (also
private): `core/src/band_style_progs.c` and `.h`, and `tools/stylenotes/style_prog_notes.c` with a
sentence on each, which the engine does not need. All three are committed; do not edit them by hand.

```
python tools/bandgen/gen_style_progs.py --in <folder with the text files> [--in <another>] --reader build/win/tools/bandgen/Release/sc_prog_read.exe
```

`sc_prog_read` comes with a build that has `SC_BUILD_TOOLS` on, which is the default. It hands the chord lines to the song
library, so a line means here what it means in a song file, and tells the generator which styles, feels
and tempo ranges there are. `--check` writes nothing. The generator stops at any error, among them an
id that is in the committed table and no longer in the text files: songs store ids, so one that shipped
stays (`--drop ID` if it must go). The numbers of progressions may move; nothing stores them. It runs
the brand check on what it wrote. `tests/test_style_progs.c` checks the tables, and
`sc_render --list-progs STYLE` and `--style-prog ID` show and play them.

A block may have a form, `form = A8 A8 B8 A8` between `bars` and `feels`: the line of a song file, but only the
forms in the table `FORMS` at the top of the script. Each section is a group of chord lines under a comment
line with its letter (`# A`, or `# A2`), and a style opens with a form only if it is the 12-bar one.
