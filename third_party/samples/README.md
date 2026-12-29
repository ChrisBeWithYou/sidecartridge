# Bundled samples: where they come from

The sample data in `core/src/samples/` is made from recordings other people gave away:
to the public domain, or under a licence that asks only for credit. A few are notes of our own
engines, and sections mixed here from single players. This folder is the record of that: which recording each sample came from, the licence its source states,
the licence texts themselves, and the credits.

## The rule

**A recording may ship only if its source itself puts it in the public domain, or under a
Creative Commons licence that lets anyone use it in a commercial recording and change it,
with or without credit.** That is two classes, and nothing else:

| Class | Licence | What it asks |
|---|---|---|
| `cc0` | CC0 1.0, a public-domain dedication | nothing; a maker may still ask for credit, and we give it |
| `cc-by-3.0`, `cc-by-4.0` | Creative Commons Attribution 3.0 or 4.0 | credit, a link to the licence, and a note of what was changed |

- The statement must be the source's own: a licence file or a plain sentence in the
  source's readme or on its maker's page, covering the files taken. It is fetched at the
  time of download and kept here unchanged.
- Refused: anything non-commercial, no-derivatives or share-alike, GPL-like licences,
  "free for music use" and other permission statements that are not a formal licence,
  anything with no stated licence, and anything of mixed or unknown origin, even when it
  would probably be fine.
- A source whose own texts differ on a condition is not used until its owner has settled
  which one holds. A request beside a public-domain dedication ("please credit us") is not
  a condition; we honour it and class the source `cc0` with `credit = courtesy`.
- No collection where each uploader makes their own claim.
- No audio taken from a commercial product: no instrument ROMs, sample discs, game or
  console audio, sound-module or drum-machine recordings, and no well-known drum breaks.
  A recording of an acoustic or electric instrument being played is fine when the person
  who made the recording released it.

What nobody recorded we make ourselves, as class `own`: notes of this project's engines and
plain synthesis (`own-notes`), and sections mixed from single players (`own-mixes`). A mix may
be made of `cc0` recordings only; `own.toml` names each one by its SHA-256. Both are under the
project's own licence and made by `tools/samplegen/own.py`.

The samples are not sold. They are part of a free, open-source instrument, and one source
asks that its samples not be sold on their own.

The drum samples in `core/src/sc_pcm_data.c` are made of three of these recordings, all `cc0`, and of
hits of our own engines: `tools/pcmgen/README.md`.

## Credits

`CREDITS.md` is the legal notice and ships with the app. It has a credit for every source
that requires one or asks for one: title, creator, where it is, the licence and a link to
it, and what we changed. It is generated from the manifest, from `credits.toml` and from
the saved licence texts. For a source whose licence requires credit the program carries a
short string (`core/src/samples/sc_smp_credits.c`, generated too): the creator, the
licence, and the name of this file. A credit given by courtesy is in this file alone; the
program has no string for it and does not name its makers. Each instrument in the bank
says whether its sound carries a credit (`none`, `courtesy` or `required`), and a required
one says which string, so a print can be given the credit lines of the sounds in it.

A source's title is written by its owner and may name a maker or a model. It stands in
`CREDITS.md` and in the source's own text under `licenses/`, and in no other file: not in
`credits.toml`, which only says on which line of the saved text the title is (with that
line's SHA-256, so a changed text stops the build), and not in the program.

## Names

Our files name no maker and no product. A source is an id of ours (`community-library`,
`old-piano-set`) and the commit it was taken at; an original is the SHA-256 and the size
of the file. That is enough to find it again, and it keeps other people's names out of our
code and data.

Some files do carry names, because the law or good manners want them to, and they are
third-party notices: do not tidy them.

- `licenses/<source>/`: each source's licence file and readme, byte for byte as fetched
  (`.gitattributes` keeps line endings out of it). The readme says what the source is
  called and who made it.
- The generated `CREDITS.md`: titles, creators and links exactly as their owners write
  them. Titles are here and in `licenses/` only.
- `credits.toml`: the creators' names and the links, which the notice is made from. No
  title.
- `core/src/samples/sc_smp_credits.c`: the creator's name for a required credit only. No
  title, and nothing of a credit given by courtesy.

## What is here

| File | What |
|---|---|
| `sources.toml` | the sources: our id, the class, the credit duty, the pinned revision, the sentences the licence texts must contain |
| `recipe.toml` | how each sample is made from its original, parameter by parameter |
| `own.toml` | which `cc0` recordings our own sections are mixed from |
| `credits.toml` | creator and links of each credited source, as its owner writes them, and where its title stands in its saved text |
| `manifest.json` | generated: one row per shipped sample, every field |
| `MANIFEST.md` | generated: the same as tables |
| `CREDITS.md` | generated: the credits. The legal notice; ships with the app |
| `licenses/<source>/` | generated: that source's licence file and readme, unmodified |

A manifest row holds: the shipped sample's id and place, its instrument, key range and
root, rate and loop points, the source's id, class, credit duty and pinned revision, the
SHA-256 and size of the original, the licence's name, version and link, the sentence of
the source that states it and the file that sentence is in, the date of download, the
SHA-256 of the shipped data, and what was done to get from one to the other.

## Finding an original again

The tools keep a private map, outside the repository, from each source id to its address
and from each hash to a path (`tools/samplegen/README.md`, "The private map"). Without it:

1. Read `licenses/<source>/`: the readme names the source. For a credited source,
   `CREDITS.md` has its address.
2. Get the source at the revision in `sources.toml` (a full commit id).
3. `python -I tools/samplegen/fetch.py --from-clone SOURCE DIR` hashes the audio files in
   that checkout and takes the ones the recipe asks for, whatever they are called.

## Adding a sample

1. **Pick the source and read its licence yourself.** The licence file and the readme,
   both, at the revision you will pin, and the maker's page if there is one. Do not go by
   what a hosting site says it detected. Decide the class: `cc0`, `cc-by-3.0` or
   `cc-by-4.0`. Anything else, and any pair of texts that differ on a condition, is a no.
   If a text asks for something that is not a condition (credit, a link), it is `cc0` with
   `credit = courtesy`. When in doubt, leave it out and write down the sentence that made
   you doubt.
2. **Check what the recording is of.** A played instrument or a hit, recorded by the
   person or group releasing it. Not a preset, a product demo or a resampled machine.
3. **Add the source to `sources.toml`** under an id of ours that names no one: class,
   credit, the full commit id, its licence files (`ship = true` for the ones to keep
   here), the words they must contain (`require`), and the one sentence to quote and the
   file it is in. Choose sentences without names in them.
4. **Add its address to the private map** (`paths.json`): the base address at the pinned
   commit and the address of each licence file.
5. **Fetch.** `python -I tools/samplegen/fetch.py --add SOURCE PATH...` fetches the
   licence texts, runs the gate, fetches the files and prints the SHA-256 of each. The
   gate has to say `found` for every string and must not say `REFUSED`.
6. **Look at the original.** `python -I tools/samplegen/probe.py --source SOURCE` prints
   pitch, level over time and channel likeness; file names are often an octave out.
7. **Add zones to `recipe.toml`**, each with `orig = "<SHA-256>"`. Our ids and names stay
   generic: an instrument and a note or a slot (`upright_piano_c3`, `dry_kit_snare`,
   `upright_piano_c2`), never a maker's or a product's name. One source per instrument.
8. **If the source carries a credit, add it to `credits.toml`**: creator and links as the
   owner writes them, and the lines of its text that ask for credit. Do not type the
   title: give the saved file and the line it stands on, with the SHA-256 of that line
   (`title_file`, `title_line`, `title_sha256`, and `title_strip` for a list or heading
   mark in front of it).
9. **Measure.** `python -I tools/samplegen/process.py --only ZONE`. Read the warnings; a
   loop whose ends do not match, a level step across the loop or a tuning far from the key
   wants another loop point or another original.
10. **Build.** `python -I tools/samplegen/process.py` rewrites the data, the manifest,
    `CREDITS.md` and `licenses/`.
11. **Listen.** `python -I tools/samplegen/listen.py --out build/listen/sampler-tooling`,
    and listen to the held notes for clicks and wobble.
12. **Verify.** `python -I tools/samplegen/verify.py --rebuild`, then
    `python tools/brandcheck/brandcheck.py`.
13. **Commit together** the recipe, the source list, the credits, the data, the manifest
    and the licence texts. A sample without its row and its licence text is not finished.

To remove a sample, take its zone out of the recipe and build again. The licence folder
and the credit of a source that is no longer used go with it.

## Checking again

    python -I tools/samplegen/verify.py              # standard library only, no network
    python -I tools/samplegen/verify.py --rebuild    # with the cache: remake and compare
    python -I tools/samplegen/fetch.py --check       # the cache against its own logs

`verify.py` fails if a shipped sample has no complete manifest row; if a row names a
source whose class is not one of the three; if a licence text is missing, is not the file
that was fetched, lacks the quoted sentence or carries a condition the rule refuses; if an
instrument from an attribution source has no credit line, or a credit line's source has
no licence text; if `CREDITS.md` or the credit strings are not what the generator writes;
if the line a title is taken from has changed; if a title, or a word of one that is not a
word of our own names, is in the generated C or in any file here or in `tools/samplegen`
other than `CREDITS.md` and `licenses/`; if an instrument credited by courtesy points at a
string of the program, or a name of a courtesy source's creators is in the generated C;
or if any shipped byte differs from its manifest hash. With the cache present it also
checks every original against its hash and size.

## Held

A source marked `held` in `sources.toml` is not used: nothing of it is built and nothing
of it may be written into the repository. One is held now: a tine electric piano whose
licence file says attribution alone for the samples, while the mapping files beside the
samples, at the same revision, still say share-alike. Its gate fails on that, no audio
was taken from it, and it stays out until its owner or ours settles which text holds.
