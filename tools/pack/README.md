# pack

Makes the sound pack: 280 single sounds of the five engines as WAV files, for people who want them on
their sampler without the app.

    cmake --build build/win --config Release --target sc_render
    python -I tools/pack/gen_pack.py --render build/win/tools/render/Release/sc_render.exe

It writes `build/pack/sidecartridge-sounds-1/`, which is not tracked. `--out DIR` puts it elsewhere, `--replace`
makes it anew. Standard library only, no network. The same source gives the same bytes.
At the end it reads every file back and stops if one is silent or the same as another, if a
folder is not at its level, or if a percussion hit starts late or is cut off.

## What is in it

One folder per chip (`6581`, `8bit`, `4bit`, `fm`, `wave`), and in each:

| Folder | Files | Level |
|---|---|---|
| `kit-1` | 12 drums of the engine's own kit | one gain for the kit |
| `kit-2` | 12 drums of the sampled kit; on `wave`, which has none, of the machine kit | one gain for the kit |
| `percussion-1` | 8 hits of hand percussion of the engine's own kit | one gain for the folder |
| `percussion-2` | the same 8 as `kit-2` has them | one gain for the folder |
| `notes` | 8 instruments on C, held for a second | each at the same peak |
| `fx` | the 8 effect sounds; riser and fall last a bar | each at the same peak |

The peak is -4.4 dBFS, as in the prints. Names begin with the sound, because a sampler's screen is small.
The eight hits are clap, shaker, tambourine, cowbell, clave, high and low conga and conga slap. The two
percussion folders of a chip hold different sounds, not copies. The sampled kit has no percussion of its own
and takes that of the engine's tight kit, so `percussion-2` is the tight kit's there, and the machine kit's on
`wave`. The percussion has a gain of its own, so its level against the drums of the kit is not the one the band
plays it at.

`README.txt`, `LIST.txt` and `LICENSE.txt` lie beside them.

`pack.song` is what the renderer plays from: 120 BPM, C major, one bar of Csus2 (the sparkle needs a chord),
every effect off, width 0. Which instruments are in it is the table at the top of `gen_pack.py`.

## Licence of the sounds

CC0 1.0. The kicks, snares and toms of the sampled kit contain recordings from `third_party/samples/`, which are
CC0 as well (`tools/pcmgen/README.md`); the pack says so and lists them. The instruments in the table are
synthesised, and so is all the percussion. Before putting another one in, check that it holds no recording
from a source that asks for credit: that would make the pack's licence untrue.
