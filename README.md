# sidecartridge

**The part of the band your sampler does not have.**

<table>
  <tr>
    <td><img src="docs/images/stage-8bit.png" width="280" alt="The Stage screen with the 8-bit chip: an amber pixel-art flower for the chord C major 7 on a black background, with four players drawn as flat shapes below it. Style: soul, 104 BPM."></td>
    <td><img src="docs/images/stage-16bit.png" width="280" alt="The Stage screen with the 16-bit FM chip: a flower with shaded blue petals for the chord D7 in front of purple mountains and a checkered floor, with four players below it. Style: afrobeat, 104 BPM."></td>
  </tr>
  <tr>
    <td align="center">8-bit chip</td>
    <td align="center">16-bit FM chip</td>
  </tr>
  <tr>
    <td><img src="docs/images/stage-wave.png" width="280" alt="The Stage screen with the wavetable cartridge: a glowing amber flower for the chord F over a landscape of blue waves with one bright line through it, an orange horizon, and five players lit from inside. Style: synthwave, 104 BPM."></td>
    <td><img src="docs/images/stage-6581.png" width="280" alt="The Stage screen with the 6581-style chip: a flower for the chord C major 7 built from character cells in woven shades of ochre, on a dark blue field with brown and lavender raster bars and a lavender border, with four players below it that each show how far their filter is open. Style: soul, 104 BPM."></td>
  </tr>
  <tr>
    <td align="center">Wavetable</td>
    <td align="center">6581-style chip</td>
  </tr>
</table>

sidecartridge is an open-source music instrument for small Linux handhelds built on the
H700 chip. It starts from chords: you write a progression with one button per chord, a band
plays it in the style you pick, and when a chord changes, every player follows it. The loops
are made to be recorded and chopped by a hardware sampler. It also works on its own, with
headphones and a handheld you may already own. There are desktop builds for Windows and Linux
too, played with a game controller or the keyboard.

**Status: early.** There is no release and nothing to download yet. You build it from source.
"sidecartridge" is a working title.

**New to it?** [The first ten minutes](docs/playing.md) goes from the start screen to a printed
loop, one step at a time.

## Contents

- [What works today](#what-works-today)
- [Not yet](#not-yet)
- [What it will not do](#what-it-will-not-do)
- [Who it is for](#who-it-is-for)
- [Try it](#try-it)
- [Controls](#controls)
- [How it is built](#how-it-is-built)
- [Contributing](#contributing)
- [Project rules](#project-rules)
- [Credits](#credits)
- [Status and license](#status-and-license)

## What works today

- **A start screen.** A cartridge seats and a menu offers START, CONTINUE, LOAD, NEW and EXIT.
  START opens a ready band, soul on its opening chords, to play with at once. CONTINUE and LOAD
  are there once you have saved a song. The cartridge goes through the chips while you look;
  L1 and R1 step by hand, and START and NEW take the chip that is shown.
- **A band in 31 styles.** Each style has a chord part, a bass and a drummer, with its own
  patterns and timing. Change the chords and every part is worked out again.
- **Your own chords.** On the Chords screen the four face buttons place the chords of the key,
  and a second bank holds the rest. Hold a D-pad direction for a 7th, a sus, a 9th or a
  dominant chord. There is undo and redo. The band plays what you write from the next bar. A
  song holds up to 32 chords in a loop of up to 32 bars.
- **Chord detail.** A table with every chord's root, triad, 7th, added notes, fifth, bass note
  and length, and a line for the song's key, mode and bars.
- **Chords to start from.** Every style has progressions written for it, 368 in all, and there
  is a general list of 48. The CHORDS list shows each with its key, tempo and length. Picking
  one brings only its chords, and major or minor with them: the band, the key note and the
  tempo stay as they are.
- **Songs.** The band page's SONG row opens, saves, copies, names and starts songs. A song is a
  text file you can read, in a `songs` folder beside the program. The ready band from START is
  kept only when you SAVE it. From then on the song saves itself a few seconds after each
  change. A NEW song gets its file with the first change you make.
- **Takes.** Ask for a new take and the band plays the same chords a little differently.
  The same take always gives the same notes.
- **Five sound chips.** An 8-bit one (2A03-style), a 16-bit FM one (4-operator), a modern
  wavetable one with wide, detuned chords and a growling bass, a 6581-style one with a
  resonant filter, moving pulses and sync leads, and a 4-bit wave one with hand-drawn waves,
  glassy bells and gritty basses. Swap them while the music plays.
- **The Stage.** A chord flower and the players move with the music. Four of the chips have a
  look of their own; on the wavetable one the landscape is a table of waves that moves with
  the chords and the bass, and on the 6581-style one raster bars swing with the beats in a
  palette of 16 colours.
- **The band page.** Song, chip, style, how busy the band is, who plays and the sound each
  player has, and the effects, all on one page. Every style brings its own instruments, and
  each player has a shelf of others to pick from, sorted into families; a drummer has five
  kits.
- **Two effects for the whole band.** SPACE is echo and a room, TONE closes a filter and adds
  dirt. Every style sets its own amounts; turn them up or down, or leave them to the style.
- **Melody.** Hold R1 and the D-pad and the face buttons play eight notes that fit the chord
  you hear, over three octaves. A strip on the screen shows which button is which note.
- **Mutes and fills.** Mute any player at once, or press R2 on the Stage for a drum fill.
- **The Print page.** Print a loop, a chop-ready loop cut into equal slices, several takes in
  one file, or one-shots of drums or chords, each hit with every effect that is on. A live
  print is silent first, then starts on an exact sample while your sampler records. A file
  print saves a WAV and adds a line to `prints.txt` beside it that says what the file is: its
  chords, key, tempo and length. Muted players are left out.
- **Help.** Hold Select for a page that lists every button of the screen you are on.
- **Prints from the command line,** with one stem per player as well, from a style or from a
  saved song.

| The start screen | Write your own chords |
|---|---|
| ![The start screen: a cartridge labelled 8-BIT with a flower in its window, the name sidecartridge below it, and a menu along the bottom with START, CONTINUE, LOAD, NEW and EXIT. CONTINUE is lit and the top line names the last song, C major 1.](docs/images/start-menu.png) | ![The Chords screen in C major, 4 bars at 104 BPM: a row of slots holding C, G, A minor and F major 7, the name of the chord under the cursor in large letters, a cross of colours for the D-pad (7th, 9th, sus, dominant) and a cross with the four chords on the face buttons.](docs/images/chords-written.png) |

| Every part of a chord | Chords written for each style |
|---|---|
| ![The chord detail view: a line with key C, mode major and 5 bars, then a table with one row for each of four chords and columns for root, triad, 7th, added notes, fifth, bass and length. The length of the last chord, F major 7, is lit and says 2 bars.](docs/images/chord-detail.png) | ![The CHORDS list: a line for an empty song, then the group for the soul style with nine progressions, each with its key, tempo and length in bars. The first, called climb, two endings, is lit, and its chords in C major and a short description are at the bottom.](docs/images/list-chords-soul.png) |

| Save a song | Open one again |
|---|---|
| ![The band page with the SONG row open just after a save: the song is named C major 1 and marked SAVED, with its key, tempo, style and length, and a row of things to do: OPEN, SAVE, COPY, NEW, CHORDS, NAME and TITLE. Rows for chip, style, busy, players and effects are below.](docs/images/picker-song-8bit.png) | ![The SAVED SONGS list with three songs, each with its key, tempo and number of chords. The song C major 1 is lit.](docs/images/list-songs.png) |

| Pick a chip | Each chip has its own look |
|---|---|
| ![The band page with the CHIP row open on 16-bit FM, chip 4 of 5, and rows for song, style, busy, players and effects around it](docs/images/picker-chip-16bit.png) | ![The band page with the CHIP row open on the 6581-style chip: its flower in a lavender frame in front of raster bars, and the name 6581 SYNTH in wide pixel letters](docs/images/picker-chip-6581.png) |

| Pick a style | Play a melody |
|---|---|
| ![The band page with the STYLE row open on soul, style 13 of 31, showing its drum pattern as a ring of kick, snare and hats](docs/images/picker-style-8bit.png) | ![The Stage with the melody strip: eight notes, four on the D-pad and four on the face buttons, two of them lit](docs/images/melody-8bit.png) |

| Print it |
|---|
| ![The Print page set to 16 chops, with rows for slices, drums, count-in and output, a summary of what you get, and one large print button](docs/images/print-chops.png) |

All screenshots are from the desktop build at 640x480, the size of the main target screen.

## Not yet

- **A handheld test of the newer parts.** An earlier build ran on a handheld. The Chords screen,
  saved songs and the start screen's menu have only been tried on the desktop so far.
- **Recording a melody.** You can play one over the band, but it is not kept and is not part of
  a print.
- **Stems from the app.** They are made on the command line only.
- **Arp and lead players** with parts of their own.
- **Tape and vinyl in the app.** Both effects are in the engine, in the command-line renderer
  and in song files. The app has no button for them yet: its EFFECTS row has SPACE and TONE.
- **More chips:** a 16-bit sampler and others.
- **More scenes** for the Stage, by chip and genre. The 4-bit wave chip borrows the 8-bit
  look.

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

The app opens on the start screen with START lit. Press South (the K key) and the band plays;
Start (Enter) stops and starts it. A game controller works, and so does the keyboard:

| Handheld | Keyboard |
|---|---|
| D-pad | Arrow keys |
| North, West, South, East | I, J, K, L |
| L1 / R1 | Q / P |
| L2 / R2 | W / O |
| Start | Enter |
| Select | Tab or Right Shift |
| Quit (Menu + Start) | Escape |

Hold a key as you would hold a button: Select + R1 is Tab held, then P.

Add `--screen stage` to skip the start screen, or `--style reggae` to start in another style
(the last song is then not opened). `--help` lists every option. Songs go into a `songs` folder and file prints into a `prints`
folder, both beside the program.

For Linux, see [docs/build.md](docs/build.md). [The first ten minutes](docs/playing.md) shows
what to press next.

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

# Keep a band as a song file, then render a song file (one saved by the app works too)
build/win/tools/render/Release/sc_render.exe --style reggae --style-prog start --sounds --drums --save-song build/slow.song
build/win/tools/render/Release/sc_render.exe --song build/slow.song --drums -o build/slow.wav

# The mix as if off a cassette and a record, each from 0 to 100
build/win/tools/render/Release/sc_render.exe --style soul --drums --tape 50 --vinyl 30 -o build/worn.wav
```

`--list-progs STYLE` prints a style's progressions with their ids, and `--style-prog ID` plays
one (`start` is the one the style opens with). The other kinds of print are `loop`, `live`,
`session`, `drum-shots` and `chord-shots`. Prints are 44.1 kHz, 24-bit files unless you ask for
something else. `--help` lists every option.

### On a handheld

`bash packaging/build-port.sh` builds the PortMaster package. It needs Docker.
[docs/build.md](docs/build.md) explains the build, and
[docs/device-testing.md](docs/device-testing.md) covers installing it and lists what has and
has not been tested on a device.

## Controls

Face buttons are named by position, because the printed letters differ between devices. Hold
Select for the help page of the screen you are on (the start screen has none); the tables
below say the same.

<img src="docs/images/help-stage.png" width="400" alt="The help page for the Stage: two columns that list each button and what it does, from tap L1 for sounds, style and players to Menu + Start to quit">

### Start screen

| On the start screen | What it does |
|---|---|
| D-pad | Choose START, CONTINUE, LOAD, NEW or EXIT |
| L1 / R1 | Plug in another chip |
| Any other button | Go |
| Menu + Start | Quit |

START opens the ready band. CONTINUE opens the last song and LOAD shows the saved songs; both
are missing until a song has been saved. NEW opens the Chords screen with a blank song; it has
a plain band and no style until you pick one on the band page.

### Stage

| On the Stage | What it does |
|---|---|
| Start | Play or stop |
| L1 (tap) | Open the band page |
| L1 (hold) + D-pad or a face button | Mute or unmute a player at once; the button shows under each one |
| R1 (tap) | Open the Print page |
| R1 (hold) + D-pad or a face button | Play a melody: chord notes on the face buttons, the notes between on the D-pad |
| R1 (hold) + L1 / L2 | The melody an octave up / down while held |
| R2 | Drum fill to the next bar; keep holding for more |
| Select + L1 | Everyone back in, no fill |
| D-pad Up / Down | Tempo up / down in steps of 5 BPM, from the next bar |
| D-pad Left / Right | How much the band plays |
| South, West, North, East | Play one note of the first chord while held |
| Select + Start | New take |
| Select + Left / Right | Plainer / richer chords |
| Select + Up | Drummer in or out |
| Select + Down | Other chords: the next progression in the list |
| Select + R1 | Go to the Chords screen |
| Select (hold) | Help |
| Menu + Start | Quit |

On some firmwares the launcher uses Select + Start as its own exit shortcut. There it closes
the app instead.

### Chords screen

| On the Chords screen | What it does |
|---|---|
| South, West, East, North | Put a chord in the slot: bank A has chords 1, 4, 5 and 6 of the key, bank B has 2, 7, 3 and one borrowed chord |
| D-pad (hold) + a face button | The chord with a 7th (Up), as a sus (Down), with a 9th (Left) or as a dominant (Right) |
| D-pad (tap) | Go to another slot; Up and Down move a row of eight |
| L2 (tap) | Swap the bank |
| L2 (hold) + a face button | One chord from the other bank |
| L2 (hold) + D-pad | Change the chord under the cursor in the same four ways |
| Select + a face button | The chord borrowed from the parallel key |
| R2 | Undo |
| Select + R2 | Redo |
| L2 + R2 | Take this chord out |
| Select (tap) | Open chord detail |
| Select + R1 | Back to the Stage |
| L1 + R2, or R1 + R2 | Drum fill |

The band keeps playing while you write, and a new chord is heard from the next bar. The band
page, the Print page, mutes, the melody, Start, new take and help work as on the Stage.

### Chord detail

| In chord detail | What it does |
|---|---|
| D-pad | Go to a chord and to one of its parts |
| South (hold) + Up / Down | Change that part; on BARS, double or halve the loop |
| West (hold) + Up / Down | Move the whole chord a half step |
| East | That part back to automatic |
| North | Double this chord: a copy after it |
| L2 (tap) | Go to the line with key, mode and bars, and back |
| R2, Select + R2, L2 + R2 | Undo, redo, take this chord out |
| Select (tap) | Back to the Chords screen |

### Band page

| On the band page | What it does |
|---|---|
| Up / Down | Go to another row |
| SONG: Left / Right | Choose OPEN, SAVE, COPY, NEW, CHORDS, NAME or TITLE |
| SONG: South | Do it |
| CHIP: Left / Right | Swap the chip for the whole band |
| STYLE: Left / Right | Flip through the styles and their sounds; hold to keep flipping |
| BUSY: Left / Right | Sparse, groove or full |
| PLAYERS: Left / Right | Pick a chair |
| PLAYERS: South / North | Change who sits there, or leave it empty |
| PLAYERS: West | The next sound of the family for that player; hold to go through them |
| PLAYERS: L2 (tap) | The next family of sounds |
| PLAYERS: L2 (hold) | The next chip, for that player alone |
| PLAYERS: Select + West | Back to the sound the style gives that player, on the band's chip |
| EFFECTS: Left / Right | Pick SPACE or TONE |
| EFFECTS: South / North | More / less of it |
| EFFECTS: West | Back to the amount the style gives it |
| East, or L1 (tap) | Close the page |

On the SONG row, OPEN shows your saved songs, SAVE writes this song's file now, COPY goes on in
a copy and keeps this one, NEW starts a blank song, CHORDS swaps the chords and keeps the band,
NAME gives the song another name, and TITLE goes back to the start screen. If the song has
never been saved, the first press of OPEN, NEW or TITLE says so; ask again to leave it.

The music keeps playing while the band page is open. Changes are heard from the next bar.
Mutes, the melody and fills work there too. A picked sound stays when you swap the chip: the
new chip plays the same instrument, or the nearest one it has. Another style plays with its own
sounds; go back to the first one and your pick is there again. A player on a chip of its own
joins the others when you swap the band's chip. An effect you set stays when you change the
style; one you have not touched goes along with the style. To change the melody's sound,
pick the lead's chair.

After START, a style also brings its own chords, key and tempo, so you can flip through the
styles and hear each as it was written. That stops with the first change you make to a chord,
the key or the tempo, when you pick chords from the list, and when you SAVE or COPY.

### Lists and names

| In a list | What it does |
|---|---|
| Up / Down | Go through the list |
| Saved songs: Left / Right | A page up or down |
| Saved songs: South | Open this song |
| Saved songs: West | Delete it; it asks first (South deletes, East keeps) |
| Saved songs: R2 | The last deleted song back |
| CHORDS: Left / Right | Jump to the next group |
| CHORDS: South | Play these chords |
| CHORDS: R2 | Your chords from before |
| East | Close the list |

The CHORDS list starts with an empty song and your own songs. Then come the progressions of the
band's style, and then the general groups. Chords from the list start from the top at the next
bar.

| Naming a song | What it does |
|---|---|
| Up / Down | Change the letter; hold to keep going |
| Left / Right | Move along the name |
| West | Take a letter out |
| South | Done |
| East | Leave the name as it was |

### Print page

| On the Print page | What it does |
|---|---|
| Up / Down | Go to another row |
| Left / Right | Change it: what to print, loops or slices or takes, drums, count-in, live or file |
| South | Print, or stop a file that is being saved |
| East, or R1 (tap) | Close the page |
| L1 (tap) | Go to the band page |
| Start | Play or stop |
| Any button during a live print | Stop it |

Files go into a `prints` folder beside the program and never replace an older one: a second
print of the same loop gets `-2` in its name.

## How it is built

There are three layers. `core/` is the engine, a C11 library with no SDL or operating system
calls. `platform/` is the SDL2 app. `tools/render/` is the command-line renderer, which uses
the same public API as the app. Two small libraries sit beside them and are shared by the app
and the renderer: `tools/print/` writes the WAV files and their names, and `tools/song/` reads
and writes song files. The engine is deterministic: every choice a player makes is computed
from the take number and the position in the loop, so a repeat or a new render gives the same
notes. The audio thread never allocates memory, takes a lock or touches a file.

- [Design constraints](docs/design/constraints.md): the buttons and screens every design must
  fit.
- [Chord model](docs/design/chord-model.md): how chords are stored and how the players read
  them.
- [Chord input](docs/design/chord-input.md): the button map for chord entry, as it was proposed
  before the Chords screen was built. Where the two differ, the app's help page is right.
- [Song file](docs/design/song-file.md): the text format of a saved song, with
  [an example](docs/design/song-example.song).
- [Build](docs/build.md) and [device testing](docs/device-testing.md).

## Contributing

Reports and ideas are welcome; code is by arrangement. See [CONTRIBUTING.md](CONTRIBUTING.md).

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

Early development. Expect things to change. An earlier build was tested on one H700-based
handheld; nothing added since the Chords screen has been tried on a handheld yet.

Licensed under the MIT License. See [LICENSE](LICENSE).
