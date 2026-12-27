# sidecartridge

**The part of the band your sampler does not have.**

<table>
  <tr>
    <td><img src="docs/images/stage-8bit.png" width="280" alt="The Stage screen with the 8-bit chip: a blue pixel-art flower for the chord F add9 on a black background, with four players drawn as flat shapes below it. Style: soul, 112 BPM."></td>
    <td><img src="docs/images/stage-16bit.png" width="280" alt="The Stage screen with the 16-bit FM chip: the same flower with shaded petals in front of purple mountains and a checkered floor, with five players below it. Style: afrobeat, 112 BPM."></td>
  </tr>
  <tr>
    <td align="center">8-bit chip</td>
    <td align="center">16-bit FM chip</td>
  </tr>
  <tr>
    <td><img src="docs/images/stage-wave.png" width="280" alt="The Stage screen with the wavetable cartridge: a glowing amber flower for the chord A minor over a landscape of blue waves with one bright line through it, an orange horizon, and five players lit from inside. Style: synthwave, 112 BPM."></td>
    <td><img src="docs/images/stage-6581.png" width="280" alt="The Stage screen with the 6581-style chip: a flower for the chord A minor built from character cells in woven shades of ochre, on a dark blue field with brown and lavender raster bars and a lavender border, with four players below it that each show how far their filter is open. Style: soul, 112 BPM."></td>
  </tr>
  <tr>
    <td align="center">Wavetable</td>
    <td align="center">6581-style chip</td>
  </tr>
</table>

sidecartridge is an open-source music instrument for small Linux handhelds built on the
H700 chip. It starts from chords: a band plays a progression in the style you pick, and when
a chord changes, every player follows it. The loops are made to be recorded and chopped by a
hardware sampler. It also works on its own, with headphones and a handheld you may already
own. There are desktop builds for Windows and Linux too.

**Status: early.** There is no release and nothing to download yet. You build it from source.
You cannot enter your own chords in the app yet; it plays built-in progressions.
"sidecartridge" is a working title.

## What works today

- **A band in 31 styles.** Each style has a chord part, a bass and a drummer, with its own
  patterns and timing. Change the progression and every part is worked out again.
- **Takes.** Ask for a new take and the band plays the same chords a little differently.
  The same take always gives the same notes.
- **Five sound chips.** An 8-bit one (2A03-style), a 16-bit FM one (4-operator), a modern
  wavetable one with wide, detuned chords and a growling bass, a 6581-style one with a
  resonant filter, moving pulses and sync leads, and a 4-bit wave one with hand-drawn waves,
  glassy bells and gritty basses. Swap them while the music plays.
- **The Stage.** A chord flower and the players move with the music. Each chip has its own
  look; on the wavetable one the landscape is a table of waves that moves with the chords and
  the bass, and on the 6581-style one raster bars swing with the beats in a palette of 16
  colours.
- **The band page.** Chip, style and how busy it is, chords, who plays and the sound each player
  has, all on one page. Flip through a style's own progressions as you flip through the styles. Every style brings its own instruments, and each player has a shelf of
  others to pick from, sorted into families; a drummer has five kits.
- **Three effects for the whole band.** SPACE is echo and a room, TONE closes a filter and adds
  dirt, and PUMP makes the band dip with the kick, also with the drums out, so there is room for a
  kick of your own; the lead does not dip. Every style sets its own amounts; turn them up or down, or
  leave them to the style.
- **The sound of the old hardware.** The RAW CHIP switch beside the effects, on in a new song, plays
  the old chips without a room or a filter, with one echo and with players far left and right.
- **Melody.** Hold R1 and the D-pad and the face buttons play eight notes that fit the chord
  you hear, over three octaves. A strip on the screen shows which button is which note. Press Select meanwhile to
  freeze the buttons to the scale of the key, so that each keeps its note whatever the chord.
- **Mutes and fills.** Mute any player at once from the Stage, or press R2 for a drum fill.
- **The Print page.** Print a loop, a chop-ready loop cut into equal slices, several takes in
  one file, or one-shots, each with every effect that is on: drum hits, claps and
  hand percussion, chord hits, effect hits, the notes of your scale, or the notes that fit each chord. A live print is silent first, then starts
  on an exact sample while your sampler records. A file print saves a WAV. Muted players are left out,
  but one-shots of them can still be made.
- **A kit from your song.** DRUM HITS and EFFECT HITS give you a folder with a WAV for every sound
  (`01-kick_90_Cmin.wav`), each as long as it sounds and as loud beside the others as the band has it.
  The row AS puts them into one file of equal slices instead, and chord hits and lead notes can be had
  both ways too. The effects are eight sounds of the chip you are on: a zap, a burst, a riser and a
  fall of one bar and so on. Press West to hear them before you print.
- **Your melody on your pads.** LEAD NOTES is one file of 16 single notes in the sound of the melody:
  the low tonic, then two octaves of the scale going up. CHORD NOTES is a file for each chord with
  eight notes that fit it. Nothing in them is a tune; that part is yours.
- **Help.** Hold Select for a page that lists every button.
- **Prints from the command line,** with one stem per player as well.

| Pick a chip | Each chip has its own look |
|---|---|
| ![The band page with the CHIP row open on 16-bit FM, and rows for style, chords, players and effects below it](docs/images/picker-chip-16bit.png) | ![The band page with the CHIP row open on the 6581-style chip: its flower in a lavender frame in front of raster bars, and the name 6581 SYNTH in wide pixel letters](docs/images/picker-chip-6581.png) |

| Pick a style | Play a melody |
|---|---|
| ![The band page with the STYLE row open on soul, showing its drum pattern as a ring of kick, snare and hats, and how busy the band is](docs/images/picker-style-8bit.png) | ![The Stage with the melody strip: eight notes, four on the D-pad and four on the face buttons, two of them lit](docs/images/melody-8bit.png) |

| Print it |
|---|
| ![The Print page set to 16 chops, with rows for slices, drums, count-in and output, a summary, and one large print button](docs/images/print-chops.png) |

All screenshots are from the desktop build at 640x480, the size of the main target screen.

## Not yet

- **Chord entry:** one-button chords on the handheld. The
  [button map](docs/design/chord-input.md) is designed, the screen is not built.
- **Keeping a melody in the song.** What you play is in a live print, but it is not saved with the
  song, and a file print holds only the band.
- **Stems from the app.** They are made on the command line only.
- **Arp and lead players** with parts of their own.
- **More effects:** tape and vinyl.
- **More chips:** a 16-bit sampler and others.
- **More scenes** for the Stage, by chip and genre. The 6581-style and 4-bit wave chips borrow the
  8-bit look.

There are no dates for these.

## What it will not do

The limits are on purpose. Your sampler already does the rest.

- One loop of up to 32 bars. No timeline and no song arranger.
- No mixing or mastering tools, and no drum programming.
- A print is the take you hear, not a new performance. The drummer is in it when he is playing;
  mute him or switch him out on the Print page to leave him out.

## Who it is for

- Sampler owners who want chords and basslines to chop but do not play keys.
- People who make music away from a computer.
- Handheld owners who are curious about music, and anyone who likes chip sound.

## Try it

### Windows

You need Visual Studio 2022 with the C workload, and CMake 3.20 or newer. SDL2 is downloaded
for you.

```sh
cmake -S . -B build/win -G "Visual Studio 17 2022" -A x64 -DSC_FETCH_SDL2=ON
cmake --build build/win --config Release
build/win/platform/Release/sidecartridge.exe
```

Press any button on the start screen and the band plays; Enter stops and starts it. A game controller works, and so does the keyboard:

| Handheld | Keyboard |
|---|---|
| D-pad | Arrow keys |
| North, West, South, East | I, J, K, L |
| L1 / R1 | Q / P |
| L2 / R2 | W / O |
| Start / Select | Enter / Tab |
| Quit | Escape |

For Linux, see [docs/build.md](docs/build.md).

### Make a WAV file

`sc_render` runs the same engine without the app.

```sh
# List the chips, styles and progressions
build/win/tools/render/Release/sc_render.exe --list

# Two loops of soul on the FM chip, with the drummer
build/win/tools/render/Release/sc_render.exe --style soul --engine fm --drums --loops 2 -o build/soul.wav

# The progressions written for a style, and one of them played by its band
build/win/tools/render/Release/sc_render.exe --list-progs soul
build/win/tools/render/Release/sc_render.exe --style soul --style-prog start --drums --sounds -o build/start.wav

# The loop in 16 equal regions, ready to chop
build/win/tools/render/Release/sc_render.exe --style soul --print chop --regions 16 --out-dir build

# One file per player
build/win/tools/render/Release/sc_render.exe --style soul --print stems --out-dir build

# Notes for a melody of your own: the scale in 16 slices, and a file of 8 slices for each chord
build/win/tools/render/Release/sc_render.exe --style soul --sounds --print lead-notes --out-dir build
build/win/tools/render/Release/sc_render.exe --style soul --sounds --print chord-notes --out-dir build

# A folder with a file for every drum, and one for every effect sound
build/win/tools/render/Release/sc_render.exe --style soul --sounds --print drum-shots --separate --out-dir build
build/win/tools/render/Release/sc_render.exe --style soul --sounds --print effect-shots --separate --out-dir build
```

The other kinds of print are `loop`, `live`, `session` and `chord-shots`. Without `--separate` one-shots are
slices in one file.
Prints are 44.1 kHz, 24-bit files unless you ask for something else. `--help` lists every
option.

On the sampler, load the file and chop it into equal regions, as many as its name says before `sl`:
16 regions for `soul_112_Cmaj_16sl_lead.wav`, one per pad. The slices are exactly equal, so there is
nothing to nudge. Two chord-notes files of 8 fill 16 pads; the number and the chord in the name
(`soul_112_Cmaj_8sl_02-Fadd9.wav`) say which chord of the progression to play them over.

### On a handheld

`bash packaging/build-port.sh` builds the PortMaster package. It needs Docker.
[docs/build.md](docs/build.md) explains the build, and
[docs/device-testing.md](docs/device-testing.md) covers installing it.

## Controls

Face buttons are named by position, because the printed letters differ between devices.

The app opens on a start screen. Every sound chip is a cartridge there and plays a loop in a style it drew
when the app started; the style's name is on it. After four bars the next cartridge comes, or press L1 and R1.
START goes on with the band you hear and opens the Stage. `--no-title-sound` keeps the start screen silent,
`--style soul` puts that style on every cartridge.

| On the Stage | What it does |
|---|---|
| Start | Play or stop |
| L1 (tap) | Open the band page |
| L1 (hold) + D-pad or a face button | Mute or unmute a player at once; the button shows under each one |
| R1 (tap) | Open the Print page |
| R1 (hold) + D-pad or a face button | Play a melody: chord notes on the face buttons, the notes between on the D-pad |
| R1 (hold) + L1 / L2 | The melody an octave up / down while held |
| R1 (hold) + Select | Freeze the melody: the scale of the key in a row, D-pad then face buttons, the same over every chord. Again: back to the notes of each chord |
| R2 | Drum fill to the next bar; keep holding for more |
| Select + L1 | Everyone back in, no fill |
| D-pad Up / Down | Tempo up / down by 1 BPM; held, it runs on, faster and faster. The number moves at once, the band from the next bar |
| D-pad Left / Right | How much the band plays |
| South, West, North, East | Play one note of the first chord while held |
| Select + Start | New take |
| Select + Left / Right | Plainer / richer chords |
| Select + Up | Drummer in or out |
| Select + Down | The next stop of the CHORDS row: your own chords, those left from another style, then the style's, which bring their feel; its name shows until you hear it |
| Select (hold) | Help |
| Menu + Start | Quit |

On some firmwares the launcher uses Select + Start as its own exit shortcut. There it closes
the app instead.

| On the band page | What it does |
|---|---|
| Up / Down | Go to another row |
| CHIP: Left / Right | Swap the chip for the whole band |
| STYLE: Left / Right | Flip through the styles and their sounds; hold to keep flipping. Related styles are neighbours |
| STYLE: L2 / R2 | To the family of styles before / after, such as SOUL, ROCK or JAZZ |
| STYLE: South / North | Busier / calmer: full, groove or sparse |
| STYLE: West | The style's next feel, such as SHUFFLE, SLOW 12/8 or JUMP for BLUES. The chords stay. The tempo moves only if the feel is not meant for the one that is playing: then it goes to the feel's own, and a line says so |
| CHORDS: Left / Right | Flip through your own chords, those left from another style, then the style's own progressions, and round. Each of the style's brings the feel it was written for, and the tempo moves as with STYLE: West; your own leave the feel as it is |
| CHORDS: South | The list of all chords: your songs, the style's and the general ones |
| CHORDS: North | Write your own on the Chords screen |
| CHORDS: West | Back to the chords, and the feel, from before you flipped; the tempo too if the feel had moved it and you have not changed it since |
| PLAYERS: Left / Right | Pick a chair |
| PLAYERS: South / North | Change who sits there, or leave it empty |
| PLAYERS: West | The next sound of the family for that player; hold to go through them |
| PLAYERS: L2 (tap) / R2 | The family of sounds before / after |
| PLAYERS: L2 (hold) | The next chip, for that player alone |
| PLAYERS: Select + West | Back to the sound the style gives that player, on the band's chip |
| EFFECTS: Left / Right | Pick SPACE, TONE, PUMP or RAW CHIP |
| EFFECTS: South / North | More / less of it; RAW CHIP on / off |
| EFFECTS: West | Back to the amount the style gives it |
| East, or L1 (tap) | Close the page |

The music keeps playing while the band page is open. Changes are heard from the next bar.
Mutes and the melody work there too; drum fills are for the Stage. A picked sound stays when you swap the chip: the
new chip plays the same instrument, or the nearest one it has. Another style plays with its own
sounds; go back to the first one and your pick is there again. A player on a chip of its own
joins the others when you swap the band's chip. An effect you set stays when you change the
style; one you have not touched goes along with the style. To change the melody's sound,
pick the lead's chair.

| On the Print page | What it does |
|---|---|
| Up / Down | Go to another row |
| Left / Right | Change it: what to print, loops or slices or takes, drums, count-in, live or file |
| South | Print, or stop a file that is being saved |
| West on EFFECT HITS | Hear the effects one after another, or stop them. The band is silent meanwhile and comes back where it would have been |
| East, or R1 (tap) | Close the page |
| L1 (tap) | Go to the band page |
| Start during a live print | Stop it. Hold R1 and play: the melody is in the print. The other buttons do nothing |

Files go into a `prints` folder beside the program and never replace an older one. If you play a
melody during a live print, two files are saved there afterwards: the print as you heard it, and
your line alone (`..._lead.wav`), as long and in step. A print you stop is kept up to its last whole
bar. If you play nothing, a live print leaves no file.

<img src="docs/images/help-stage.png" width="400" alt="The help page for the Stage: two columns that list each button and what it does">

## How it is built

There are three layers. `core/` is the engine, a C11 library with no SDL or operating system
calls. `platform/` is the SDL2 app. `tools/render/` is the command-line renderer, which uses
the same public API as the app. The engine is deterministic: every choice a player makes is
computed from the take number and the position in the loop, so a repeat or a new render gives
the same notes. The audio thread never allocates memory, takes a lock or touches a file.

- [Design constraints](docs/design/constraints.md): the buttons and screens every design must
  fit.
- [Chord model](docs/design/chord-model.md): how chords are stored and how the players read
  them.
- [Chord input](docs/design/chord-input.md): the planned button map for chord entry.

## Project rules

Nothing in this repository names a brand or a commercial product, apart from the software
needed to build and run it and required license notices.
[tools/brandcheck](tools/brandcheck/README.md) explains the rule and checks for it.

## Credits

The sampled sounds being prepared for the 16-bit sampler chip are made from recordings their
makers gave to the public domain or released for any use in return for credit. Where credit is
required, or asked for, it is given in [third_party/samples/CREDITS.md](third_party/samples/CREDITS.md).
[third_party/samples](third_party/samples/README.md) has the rule for what may be bundled, the
licence texts and a record of where every sample came from.

## Status and license

Early development. Expect things to change. Builds are tested on real hardware.

Licensed under the MIT License. See [LICENSE](LICENSE).
