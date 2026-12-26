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
