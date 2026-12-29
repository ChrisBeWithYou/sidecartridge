# Song files

Status: specification, format version 1.5. The code is `tools/song/` (`song_file.h`), shared by the
application and `sc_render`; `tests/test_song_file.c` tests it. A complete example is
[song-example.song](song-example.song). That test loads it and checks that saving it again gives the
same bytes.

A song file holds everything needed to hear the same song again, bit for bit, on the same version of
the engine. It is text, one setting per line, so it can be read, compared and mended by hand. File
names end in `.song`.

## 1. The file

```
sidecartridge song 1.5
name = Rainy street
key = C minor
style = soul
tempo = 112
...

[chords]
chord = 1 triad=key seventh=key length=16 # Cm7
chord = 4 triad=min seventh=b7 tensions=9 length=16 # Fm9
chord = b2 triad=maj seventh=maj7 bass=3 length=8 push=8th # Dbmaj7/F

[band]
density = groove
...

[seat 1]
role = chords
voice = 86 # poly-saw
...

end
```

- UTF-8 text. A byte order mark in front is accepted. Lines end in LF or CR LF; we write LF.
- The first line is `sidecartridge song MAJOR.MINOR`.
- Then `key = value` lines, first those of the song, then those of the sections `[chords]`, `[band]`
  and `[seat 1]` to `[seat 8]`. The order of sections and of keys does not matter. The order of
  the `chord` lines does.
- The last line is `end`. Without it the file was cut short and is refused.
- A line that starts with `#` is a comment, and so is the rest of a line from a `#` with a blank on
  both sides, except in the name. Comments are not kept: the chord symbols and the instrument names
  are written anew each time and never read.
- Blanks around keys and values do not count. Empty lines are allowed anywhere after the first line.
- Limits: 32768 bytes per file, 255 bytes per line, 32 chords. A usual song takes about 5000
  bytes, the longest there can be about 15000 with lines of up to 130.

Saving the same song always gives the same bytes. Decimal numbers are written with the fewest
digits that give the same 32-bit number back, and plainly: `100`, not `1e+02`. Only an amount below
0.0001 has an exponent.

## 2. What happens with files that are not as expected

| In the file | Result |
|---|---|
| A newer major version | Refused, and the message says to update |
| A newer minor version | Loaded, with a warning |
| An unknown key, section or chord part | Skipped, with a warning |
| A key that is missing | Its default (section 4). `tempo`, `key` and `[chords]` must be there |
| A key, section or chord part that is there twice | Refused: nobody can tell which one is meant |
| A number out of range or not a number, a misspelt chord part or `yes`/`no` | Refused |
| An unknown style, engine, instrument, pattern, feel, role, mode, density or progression | A stand-in, with a warning (section 5) |
| No `end`, control characters, a line or a file that is too long | Refused |

Refused means that nothing is loaded and the message names the line. A warning also has its line.

Unknown keys are skipped and not kept. Keeping them would mean storing text of any length with
the song, and a value we do not understand may not fit any more once the song has been changed.
The warning is there so that the application can say so before somebody saves over the file.

## 3. Versions

The minor version goes up when keys are added. A new key must have a default that leaves older songs
sounding as they did: that is how an older file is brought up to date, and nothing else is needed for
it. `newer-parts`, `style-fills` and `swing-ease` are examples: a file without them plays the older parts.

The major version goes up when the meaning of something that is there changes, or when a chord can
hold something it could not. The reader then has to translate files of the older major version. There
is no such version yet, so there is no translation in the code either; `read_version()` is where the
version is known and `finish()` where the whole file has been read.

The number of chords went from 16 to 32 before any file was given out, so the version stayed 1.0.

| Version | New |
|---|---|
| 1.1 | `hardware`. A file without it has the mode off and sounds as it did, though a new song in the application starts with it on. The section `[kept-chords]` (4.5). A file without it has no chords kept. `melody-frozen`. A file without it has the melody buttons follow the chord |
| 1.2 | `plain-drummer`. A file without it has the full drummer, or none if it says `drummer = no` |
| 1.3 | `arp-rate`. A file without it has the chip's own speed, which matters only to a seat whose chords come from one voice. Also `pump`, `pump-release`, `pump-every-beat`, the seats' `pump` and `swell-...`, `drag-least` and `drag-most`, and the band's `set-pump`. A file without them has no pump, no swell and no drag, and nobody has set PUMP by hand |
| 1.4 | `style-fills`. A file without it has the general fills everywhere, also in a style that has fills of its own by now, so an older song keeps its drummer. A new song in the application has it on |
| 1.5 | `form`, in `[chords]` and `[kept-chords]`. A file without it has no form. An older build skips the line with a warning and plays the same loop without its sections |

## 4. Every field

"Stored" fields of `sc_song` come back exactly, unless they were out of range. Then what the engine
makes of them is stored (it takes a pan of 120 for 100).

### 4.1 The song (`sc_song`)

| Field | Key | Values | Default |
|---|---|---|---|
| `tempo_bpm` | `tempo` | 20 to 400 | required |
| `key_root`, `key_mode` | `key` | A note (`C`, `F#`, `Bb`) and `major`, `minor`, `dorian`, `mixolydian`, `phrygian`, `lydian`, `harmonic-minor`, `melodic-minor` or `locrian` | required |
| `feel` | `feel` | The feel's id in the style, or its number | 0 |
| `swing_pct` | `swing` | 50 to 75 | 50 |
| `swing_grid` | `swing-grid` | 8 or 16 | 16 |
| `swing_ease` | `swing-ease` | yes, no | no |
| `drums_next` | `newer-parts` | yes, no | no |
| `own_fills` | `style-fills` | yes, no. The drummer plays the fills written for his groove, where it has some | no |
| `tone`, `space` | `tone`, `space` | -100 to 100 | 0 |
| `pump` | `pump` | -100 to 100, like `tone` and `space` | 0 |
| `pump_release` | `pump-release` | 0 to 255 percent of a beat; 0 counts as 75 | 0 |
| `pump_four` | `pump-every-beat` | yes, no | no |
| `width` | `width` | 0 to 100 | 0 |
| `tape`, `vinyl` | `tape`, `vinyl` | 0 to 100; 0 is off | 0 |
| `hardware` | `hardware` | yes, no. Hardware mode: the old chips as they were heard, without our effects. The seats' own amounts and places are stored as they are and wait for `no` | no |
| `seed` | `seed` | 0x and up to 16 digits. The engine does not read it yet; it is there for later | 0x5eed |
| `chords`, `chord_count` | `[chords]` | One `chord` line each (4.2) | required, may be empty |
| `seats` | `[seat N]` | 4.3 | empty seats |
| `frames`, `frames_sig` | not stored | Worked out from key and chords by `sc_song_compile()` after loading | |

Chords beyond `chord_count` are not part of the song and are not stored.

### 4.2 A chord (`sc_chord`)

What the player stated, in the words of [chord-model.md](chord-model.md), and never the packed bytes,
so a file survives another packing. The line starts with the degree in the scale, `1` to `7`, with
`b` or `#` before it for an accidental. The parts follow in any order:

| Field | Part | Values | Default |
|---|---|---|---|
| triad, `triad_explicit` | `triad=` | `key` (the triad the key has there), `maj`, `min`, `dim`, `aug`, `sus2`, `sus4`, `power` | `key` |
| seventh, `seventh_auto` | `seventh=` | `none`, `key` (the one the key has there), `b7`, `maj7`, `6`, `dim7` | `none` |
| tensions | `tensions=` | `9`, `b9`, `#9`, `11`, `#11`, `13`, `b13`, `no5`, with commas between them | none |
| `bass_iv` | `bass=` | `root`, or the interval above the root: `b2`, `2`, `b3`, `3`, `4`, `b5`, `5`, `b6`, `6`, `b7`, `7` | `root` |
| `length_16ths` | `length=` | 0 to 512 sixteenths; 16 is a bar | 16 |
| `push` | `push=` | `none`, `16th`, `8th`, `quarter` | `none` |
| `top_tone` | `top=` | 1 to 6: which of the chord's tones is pinned on top | free |
| `top_octave` | `top-octave=` | -1 to 9 | 4 |
| `section` | `form`, a line of its own | See below | no section starts here |

We always write triad, seventh and length, and the others when they are not at their default. The
length of the loop is the sum of the chords' lengths, at most 32 bars, and is not stored by itself.

A loop can have a form, stated in one line after the chords:

```
form = A8 A8 B8 A8
```

The sections in order: a letter from `A` to `C` and its length in bars. It is left out when the song has none.
Each section must start at the start of a chord and on a bar line, the bars must add up to the loop, and there
are 2 to 8 sections of 2 bars or more. A line that does not fit is ignored with a warning, and the song has no
form then. It is a line of its own and not a part of `chord`, so that older versions can still read the chords.
Section marks that are no valid form (an edit was left half done) are not stored.

### 4.3 A seat (`sc_seat`, with its `sc_patch` and `sc_feel`)

| Field | Key | Values | Default |
|---|---|---|---|
| `role` | `role` | `chords`, `bass`, `arp`, `lead`, `section`, `drums` | The usual lineup's: chords, bass, arp, lead, section, section, lead, drums |
| `enabled` | `on` | yes, no | no |
| `print` | `print` | yes, no | yes, on seat 8 no |
| `muted` | `mixer-mute` | yes, no. The song's own mute, not the one on the Stage: see `muted-seats` in 4.4 | no |
| `level` | `level` | 0 to 4 | 0 |
| `patch.engine` | `engine` | `chip`, `fm`, `wave`, `sid`, `quad` | `chip` |
| `patch.character` | `character` | `native`, `clean` | `native` |
| `patch.voice` | `voice` | A number from `sc_voices.h`; those are never given to another instrument. 0 is the role's own sound, 1 to 6 are those of the roles | 0 |
| `patch.macros` | `macro-tone`, `macro-shape`, `macro-motion`, `macro-space` | 0 to 1 | `sc_seat_default()` |
| `patch.ensemble` | `ensemble` | 0 to 100 | 0 |
| `feel.pattern` | `pattern` | `plain` for 0, the pattern's name (`sc_pattern_id()`), or a number for roles without a table | `plain` |
| `feel.timing_ms`, `.ghost_ms`, `.hat_ms` | `timing`, `ghost-timing`, `hat-timing` | -128 to 127 | 0 |
| `feel.drag_lo_ms`, `.drag_hi_ms` | `drag-least`, `drag-most` | 0 to 60. How late a bar is played, in milliseconds; 0 as the most is no drag | 0 |
| `feel.loose_ms`, `.strum_ms` | `loose`, `strum` | 0 to 255 | 0 |
| `feel.arp_rate` | `arp-rate` | 10 to 120 notes a second, for a chord that one voice runs through, or `chip` for a frame of the engine's own chip | `chip` |
| `feel.strum_dir` | `strum-direction` | `up`, `down`, `alternate` | `up` |
| `feel.accent_shape` | `accent-shape` | 0 to 255: how a pitched seat spreads its strength over the bar and the phrase (`sc_accent_shape`: 1 steady, 2 pocket, 3 swing, 4 off-beat, 5 clave, 6 singing, 7 machine). 0 and higher values: as the pattern is written, which is what songs saved before this have | 0 |
| `feel.accent_depth` | `accent-depth` | 0 to 100 | 0 |
| `feel.balance` | `balance` | 0 to 100, how far the top note of a chord stands out. Only read with an `accent-shape` | 0 |
| `feel.anticipate` | `anticipate` | yes, no. Not read by the engine yet | no |
| `feel.length_pct` | `length` | 0 to 120; 0 counts as 100 | 0 |
| `feel.voicing` | `voicing` | 0 to 6 | 0 |
| `feel.busy` | `busy` | 0 to 100, or `bare` | 0 |
| `richness` | `richness` | 0 to 4, or `follow` | 0 |
| `echo`, `room`, `tone`, `spread` | the same names | 0 to 100 | 0 |
| `sweep` | `sweep` | 0 to 32 | 0 |
| `pump` | `pump` | 0 to 100 | 0 |
| `swell_from`, `swell_to` | `swell-from`, `swell-to` | 0 to 100 percent under full level | 0 |
| `swell_beats`, `swell_turn` | `swell-beats`, `swell-turn` | 0 to 255 beats, 0 being the chord; 0 to 99 percent | 0 |
| `swell_curve` | `swell-curve` | `even`, `late`, `early` | `even` |
| `pan` | `pan` | -100 to 100 | 0 |
| `voice_cap` | `voice-cap` | 0 to 32 | 0 |
| `player` | `player` | 0 to 254, or `edited` | `edited` |
| `take_seed` | `take-seed` | 0x and up to 8 digits, as they are for the take that was saved | `sc_song_demo()`'s |

Patterns go by name because their numbers may change when the tables grow. The contents of a pattern,
an instrument or a style can still change from one version of the engine to the next. The file says
which one is played, not every note.

### 4.4 What belongs to a song but is not in `sc_song`

This is how the band was put together and how it was left. Only `muted-seats` changes what is heard.
The application needs the others to rebuild the band when the player goes on changing it.

| Where | Key | Values | Default |
|---|---|---|---|
| song | `name` | What the player calls the song, at most 63 bytes | empty |
| song | `style` | A style id, or `none`. The feel and the names of prints need it too | `none` |
| `[band]` | `density` | `bare`, `sparse`, `groove`, `full` | `groove` |
| `[band]` | `progression` | The id of the built-in progression the chords came from, of the general list or of a style, or `none` for the player's own. The `chord` lines are what counts | `none` |
| `[band]` | `engine` | The band's chip; a seat may have another | `chip` |
| `[band]` | `richness` | 0 to 4, or `style` | `style` |
| `[band]` | `drummer` | no: the drummer was sent home | yes |
| `[band]` | `plain-drummer` | yes: the style's plain drummer plays, for a beat made elsewhere. What he plays is in his seat like everything else (`pattern`, `timing`, `loose`); this says that he is to come back when the band is built anew. In a style without one it is only a wish | no |
| `[band]` | `muted-seats` | The players who were muted on the Stage: seat numbers with commas between them, like `2,8`, or `none` | `none` |
| `[band]` | `take` | Which take the seats' seeds belong to, 0 is the first | 0 |
| `[band]` | `chords-tone` | 0 to 1: the chords' Tone set by hand, or `style` | `style` |
| `[band]` | `set-tone`, `set-space`, `set-pump` | 0 to 100: TONE, SPACE and PUMP set by hand, or `style` | `style` |
| `[band]` | `melody-frozen` | yes: the melody buttons keep the scale of the key over every chord. no: they follow the chord | no |
| `[seat N]` | `seated` | Who was put in this chair by hand: a role, `nobody`, or `style` | `style` |
| `[seat N]` | `picked` | A sound picked by hand: `role=` and `style=` it was picked for, then `voice=` and `engine=` if set; or `none` | `none` |

A song opens as it was left, with the same players muted. There are two mutes, and they are two
switches in a row: a player is heard only if neither is on.

- `muted-seats` is the mute on the Stage (`SC_CMD_SEAT_MUTE`). The player can let everybody on this
  list in again with the mute buttons.
- `mixer-mute` in a `[seat N]` is `sc_seat.muted`, a part of the song itself, which the mute buttons
  do not reach. The demo sets it on seats nobody uses, and a player who is given a seat gets it
  cleared.

The two have different names because they are different things. Neither says anything about the
other, so no pair of values contradicts itself. A muted player still counts as one of the band: the
others play the notes they play with him.

### 4.5 The chords one can go back to

A song in the application has the player's own chords and those of its style, and one can flip between
them. The section `[kept-chords]` holds those that are not playing. It is there only when there is
something to keep, it is never heard, and a file without it opens as it always did. Chords that are built
in are kept only as an id, never as chords: `chord` lines here are always the player's own.

| Key | Values | Default |
|---|---|---|
| `chord` | The player's own chords while others play, a line each as in 4.2 | none |
| `form` | The form of those chords, as in 4.2 | none |
| `mode` | Their mode. Their key is the song's | the song's |
| `progression` | Instead of `chord` lines: the id of the built-in progression of the general list that was picked. With `chord` lines it is not read | none |
| `other-style` | The id of a progression left over from the style before | none |
| `song` | The name of the song the player's own chords were taken from, as `name`. With neither `chord` nor `progression` it is about the chords in `[chords]` | none |

A build from before this section skips it with one warning, and goes on in a copy of the song (section 7).

## 5. Names this build does not know

| Unknown | What is used |
|---|---|
| Style, progression | `none` |
| Feel | The style's first |
| Engine | `chip` |
| Instrument | The role's own sound |
| Pattern | The one the style gives that seat at that density, or that of a plain style |
| Role | The seat stays empty |
| Mode | Major |
| Density | `groove` |
| A picked sound with anything unknown in it | Left out |

An instrument that is known but that the seat's engine does not have is kept. The engine plays its
stand-in, as always.

## 6. What is left out on purpose

- Fills, held chords and a mute that is still waiting for its beat. They are a performance on the
  Stage and over when the song is saved. Mutes that are on are stored (4.4).
- The player of the melody buttons when no lead sits on the Stage. The application adds it to the
  engine's copy only.
- Print settings, sound output, screen and buttons. They belong to the application, not to a song.
- Rendered audio and compiled harmony.

## 7. Saving safely

`song_save()` writes `NAME.song.N.tmp` next to the file, forces it onto the card, and renames it over
`NAME.song`. N is the number of the running process, so two programs that save the same song at once
do not write into each other's file: the last one to finish wins, with a whole song. At any moment
there is either the old song or the new one under the name. If anything fails, the old one is
untouched. It refuses to write over a file unless told to. A `.tmp` left behind by a crash is never
listed and never read. `song_sweep()` removes those of other processes; the app calls it once after it
starts, before it lists the songs, because nothing else writes to its songs folder.

`song_save_new()` makes a file name from the song's name (lower-case letters, digits and `-`, so it
is valid on every system) and adds `-2`, `-3` and so on when it is taken. `song_list()` gives the
songs in a folder.

In the application (`song_session.h` has the rules) the songs are in `songs/` beside the program.
`songs/last-song.txt` holds the file name of the last one saved or opened, and `songs/deleted/` the
ones that were deleted. A file with anything in it that this build did not understand is not written
over: the song goes on in a copy.

What the start screen's cartridges play is never written; the band START takes from there not until
somebody saves it. A file with
nobody on any seat, one that has only `tempo`, `key` and `[chords]`, gets the ready band when the
application opens it, and is written with that band once it is changed. `sc_render --song` plays it as
it is, which is silent. The list in the application (`song_list_newest()`) also shows what it cannot read,
with the reason, and names ending in `.song.txt`, which it does not load.

## 8. sc_render

- `--song FILE` renders a saved song. Options given with it change it, wherever they stand on the
  line: `--engine`, `--bpm`, `--prog`, `--comp`, `--richness`, `--echo`, `--ensemble`, `--width`,
  `--tone`, `--sweep`, `--room`, `--song-tone`, `--space`, `--pump`, `--hardware`, `--voice`, `--drums` and `--take`.
- `--style`, `--tier`, `--feel`, `--drums-next`, `--style-fills`, `--sounds` and `--kit` are refused with it. They set
  up another band, and it would be a guess which of the song's own settings should survive that.
- `--take N` is take N of the song, whichever take was saved. Without it the saved take is rendered.
- The drummer is in the file as he was when the song was saved, and as always he is rendered only if
  his seat's `print` is yes. `--drums` lets him in.
  The same holds for any other seat saved with `print = no`: it is not in a render at all, so
  `unmute` does not bring it in. `--voice SEAT=SOUND` brings it back, as it brings in any seat, and it
  then plays that sound.
- Players in `muted-seats` stay silent, also with `--drums`. A plain render mutes them in the engine
  before it starts, as the Stage does, so `--live "unmute:bass@1.1.1"` can let one in. A `--print`
  leaves them out as the application's Print page does: they play on unheard and get no stem.
  One-shots (`drum-shots`, `perc-shots`, `chord-shots`, `lead-notes`, `chord-notes`) are the exception, there as
  here: they are asked for by instrument, so they are made whether or not its player is muted.
- `--save-song FILE` writes the song that all other options describe. It renders only if `-o`,
  `--print` or `--session` is given as well, and it writes over a file only with `--replace`.

## 9. Adding a field

A new field in `sc_song`, `sc_seat`, `sc_patch` or `sc_feel` is lost on saving until it has a row in
one of the tables at the top of `tools/song/song_text.c`. Give it one there, a default that leaves
older songs as they were, a value in `test_every_field()`, a row above, and raise the minor version.
The size checks in `song_text.c` catch most fields that were forgotten, but not a byte that lands in
padding.
