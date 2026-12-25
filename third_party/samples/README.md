# Bundled samples: where they come from

The sample data in `core/src/samples/` is made from recordings other people gave to the
public domain. This folder is the record of that: which recording each sample came from,
the licence its source states, and the licence texts themselves.

## The rule

**Only recordings under CC0 1.0 (a public-domain dedication) may ship, and only when the
source itself says so.**

- The statement must be the source's own: a licence file or a plain sentence in the
  source's readme or on its maker's page, covering the files taken. It is fetched at the
  time of download and kept here unchanged.
- Nothing under an attribution, share-alike or copyleft licence, nothing "free for music
  use", nothing with no stated licence, even when it would probably be fine.
- A source whose own texts disagree with each other is not used until its owner has
  settled which one holds.
- No collection where each uploader makes their own claim.
- No audio taken from a commercial product: no instrument ROMs, sample discs, game or
  console audio, sound-module or drum-machine recordings, and no well-known drum breaks.
  A recording of an acoustic or electric instrument being played is fine when the person
  who made the recording dedicated it.

## What is here

| File | What |
|---|---|
| `sources.toml` | the sources: where they are, the pinned revision, their licence files, the sentences those must contain |
| `recipe.toml` | how each sample is made from its original, parameter by parameter |
| `manifest.json` | generated: one row per shipped sample, every field |
| `MANIFEST.md` | generated: the same as tables |
| `licenses/<source>/` | generated: that source's licence file and readme, byte for byte as fetched |

A manifest row holds: the shipped sample's id and place, its instrument, key range and
root, rate and loop points, the source's name, URL and pinned revision, the original
file's name and URL, the author or recordist as the source states them, the licence's
name, version and URL, the sentence of the source that states it and where that sentence
is, the date of download, the SHA-256 of the original and of the shipped data, and what was
done to get from one to the other.

Names in this folder: our own sample, instrument and file names are generic. The source
list, the recipe and the manifest also hold the sources' names, their authors and the
original file names exactly as the sources spell them, because that is what provenance is.
Those are third-party notices; do not tidy them. The licence texts are kept unmodified and
`.gitattributes` keeps line endings out of it.

CC0 asks for no credit. The authors are named in the manifest anyway, because a record of
where something came from is worth having.

## Adding a sample

1. **Pick the source.** It has to state CC0 itself, for the whole of what you take. Read
   its licence file and its readme, both, at the revision you will pin. If either one asks
   for anything (credit, no resale, a link back), stop: that is not CC0, or the source
   disagrees with itself.
2. **Check what the recording is of.** A played instrument or a hit, recorded by the
   person or group dedicating it. Not a preset, a product demo or a resampled machine.
3. **Add the source to `sources.toml`**, pinned to a full commit id: its licence files at
   that commit (`ship = true` for the ones to keep here), the strings they must contain
   (`require`), the one sentence to quote and the file it is in, and the author as stated.
4. **Fetch.** `python -I tools/samplegen/fetch.py`. The gate has to say `found` for every
   string. Originals go to the cache outside the repository, never into it.
5. **Look at the original.** `python -I tools/samplegen/probe.py --recipe FILE` prints its
   pitch, level over time and channel likeness; file names are often an octave out.
6. **Add a zone to `recipe.toml`.** Our ids and names stay generic: an instrument and a
   note or a slot (`upright_piano_c3`, `dry_kit_snare`), never a maker's or a product's
   name.
7. **Measure.** `python -I tools/samplegen/process.py --only ZONE`. Read the warnings; a
   loop whose ends do not match, a level step across the loop or a tuning far from the key
   wants another loop point or another original.
8. **Build.** `python -I tools/samplegen/process.py` rewrites the data, the manifest and
   `licenses/`.
9. **Listen.** `python -I tools/samplegen/listen.py --out build/listen/sampler-tooling`,
   and listen to the held notes for clicks and wobble.
10. **Verify.** `python -I tools/samplegen/verify.py --rebuild`, then
    `python tools/brandcheck/brandcheck.py`.
11. **Commit together** the recipe, the source list, the data, the manifest and the licence
    texts. A sample without its row and its licence text is not finished.

To remove a sample, take its zone out of the recipe and build again. The licence folder of
a source that is no longer used goes with it.

## Checking again

    python -I tools/samplegen/verify.py              # standard library only, no network
    python -I tools/samplegen/verify.py --rebuild    # with the cache: remake and compare
    python -I tools/samplegen/fetch.py --check       # the cache against its own logs

`verify.py` fails if a shipped sample has no complete manifest row, if a row names a source
that is not CC0 in the source list, if a licence text is missing or is not the file that was
fetched, if the quoted sentence is not in it, or if any shipped byte differs from its
manifest hash. With the cache present it also checks every original against its hash.

## Held

A source marked `held` in `sources.toml` is not used: nothing of it is fetched without
asking and nothing of it may be written into the repository. One is held now because its
licence file is CC0 but a readme added to it later asks for credit and that the samples
not be sold on their own, while its maker's page says CC0. Until its owner or ours settles
which text holds, the instruments only it has stay out.
