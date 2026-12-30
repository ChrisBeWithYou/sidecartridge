# pcmgen

Makes the drum samples of the sampled kits: `core/src/sc_pcm_data.c` and `.h`. The player is
`core/src/sc_pcm.c`; which drum of which kit uses which sample is the table at its top.

    cmake --build build/win --config Release --target sc_hit
    python -I tools/pcmgen/gen_pcm.py --hit build/win/tools/pcmgen/Release/sc_hit.exe
    python -I tools/pcmgen/gen_pcm.py --hit build/win/tools/pcmgen/Release/sc_hit.exe --check

Standard library only, no network. The same sources give the same bytes, and the test `pcm_tables`
makes them again on every desktop build and compares.

## Where the samples come from

| Sample | Made of |
|---|---|
| `hard_kick` | kick of the FM engine's tight kit, kick of the 8-bit engine's own kit above 300 Hz, recording `dry_kit_kick` |
| `hard_snare` | snares of the same two kits, recording `dry_kit_snare` |
| `hard_tom` | low tom of the FM engine's own kit, recording `dry_kit_tom_low` |
| `real_kick`, `real_snare`, `real_tom` | those three recordings alone |

There are no other sources.

- **Our own hits** come from `sc_hit` (`hit.c`), which plays one hit of a synthesised kit straight from
  the voice: no character, effect or mix, so work on those does not change a sample.
- **The recordings** are read from the committed data in `core/src/samples/sc_smp_dry_kit.c`, not from the
  originals. Each has its row in `third_party/samples/MANIFEST.md`: a drummer's kit, dedicated to the
  public domain (CC0 1.0) by those who recorded it, no credit asked for. The licence text is in
  `third_party/samples/licenses/jazz-kit/`. A sample from a source that asks for credit would need the
  credit in the program too, as for the samples there; none here does.

The rule for any other source is the one in `third_party/samples/README.md`. Nothing recorded from a
machine, a product or a game.

## What is done to them

Layers are brought to peak 1, filtered and added, pushed into a soft clip, cut to length and faded.
Every sample is then written twice:

- `held`: 8000 or 11025 values a second, 8 bits, 128 is nothing. Played as it is by the FM engine, and
  on sixteen levels by the 6581-style and the four-channel engine.
- `delta`: one bit a step at 33144 steps a second, for the 8-bit engine. The generator follows the
  counter the player has. Loud highs cannot be followed: that is the sound, and `push` makes up the level.

## Changing one

Edit `SAMPLES` in `gen_pcm.py`, run it, look at the levels in `k_hits`, run `test_pcm`, `test_bank` and
`pcm_tables`, and listen. If a synthesised kit used here is retuned, `pcm_tables` fails until the
tables are made again. Songs store the kit's number: change a kit's sound only as you would any other.
