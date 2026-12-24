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

`--check` validates and prints the summary without writing. After regenerating,
update the expected counts at the top of `tests/test_band_tables.c` if the summary
changed, and rebuild: that test checks the tables' invariants.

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
