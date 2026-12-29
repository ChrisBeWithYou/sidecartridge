# sidecartridge

**The part of the band your sampler does not have.**

[![Build status](../../actions/workflows/build.yml/badge.svg)](../../actions/workflows/build.yml)

<p align="center">
  <img src="docs/images/hero.gif" width="640" alt="The Stage in motion: a flower drawn from the notes of the current chord, the chord's name at the top, and the players in a row below, moving as they play.">
</p>

With sound, in 75 seconds: chips, styles, chords, mutes, a fill, a melody and a print.

https://github.com/user-attachments/assets/c2f5dea3-5238-4df7-a045-c3888775c856

sidecartridge is a chord machine with a band attached. Pick a sound chip, pick a style and
place a few chords, and the band plays them: chords, bass and drums. Then it prints the loop
for your hardware sampler, with a silent count, a hard downbeat and an end cut to the sample.

It runs on Linux handhelds through PortMaster, and on Windows and Linux desktops. Free and open source.

**Status: early.** No release and nothing to download yet; you [build it from source](#try-it).
The name is a working title.

## From nothing to a sample

<table>
  <tr>
    <td width="340"><img src="docs/images/band-chip.png" width="320" alt="The band page open on the CHIP row, with the chosen sound chip in the middle and the other rows around it."></td>
    <td><b>1. Pick a chip.</b><br>Nine of them, from 8-bit pulses to sampled strings and wide wavetables. The whole band changes instruments at the next bar, without stopping.</td>
  </tr>
  <tr>
    <td><img src="docs/images/band-style.png" width="320" alt="The band page open on the STYLE row, with the name of the style and its drum pattern drawn as a ring."></td>
    <td><b>2. Pick a style.</b><br>49 styles. Each brings its own patterns, timing, sounds and, until you write something, its own chords, key and tempo.</td>
  </tr>
  <tr>
    <td><img src="docs/images/chords-screen.png" width="320" alt="The Chords screen: a row of slots with the chords of the loop, the name of the current one in large letters, and a cross that shows which chord is on which face button."></td>
    <td><b>3. Write the chords, or take some.</b><br>One button, one chord, in the key you set. Or flip through the progressions written for the style.</td>
  </tr>
  <tr>
    <td><img src="docs/images/mutes.png" width="320" alt="The Stage with two players muted: the bass and the drums are dark outlines with their numbers crossed out."></td>
    <td><b>4. Play it.</b><br>Mute players, call for a fill, make it busier, ask for another take, play a melody on top.</td>
  </tr>
  <tr>
    <td><img src="docs/images/print-loop.png" width="320" alt="The Print page set to a loop: rows for what to print, how many loops, drums, count-in and output, a summary, and one large print button."></td>
    <td><b>5. Print it.</b><br>Arm the sampler during the silence. Stop it when the screen says so. The rest is your job.</td>
  </tr>
</table>

[The first ten minutes](docs/playing.md) walks through all of it, button by button.

## What your sampler gets

A print is audio made to be cut up. Tap R1 from the Stage and choose what kind.

| Print | What you get | What it is good for |
|---|---|---|
| **Loop** | The loop 1, 2, 4 or 8 times, bar-exact. Tails wrap round, so the end runs into the start. | As a file, drop it on a pad and let it run. No trimming. |
| **Chops** | One pass of the loop in 4, 8, 16 or 32 equal slices, opening on a struck chord. | Divide by 16 and every slice lands on a pad, in time. |
| **Session** | 2, 4, 8 or 16 takes of the same chords in one file, each looping by itself. | Digging, except that everything in the crate is in your key and at your tempo. |
| **Drum hits** | 16 hits from the drummer's kit, a file for each: kicks, snares, stick, hats, ride, crash, toms, ghost notes. | A kit that matches the loop, one hit to a pad. |
| **Chord hits** | The song's different chords, held. With up to eight of them, short stabs as well. | Replay the progression on pads, in your own order. |
| **Percussion** | Eight more hits: clap, shaker, tambourine, cowbell, clave and three congas. | The hand percussion for the same loop. |
| **Effect hits** | Eight effect sounds of the chip you are on, a file for each: a zap, a burst, a riser and a fall of one bar, and so on. West plays them to you first. | Transitions in your key and at your tempo. |
| **Lead notes** | 16 single notes in the sound of the melody, in equal slices: the low tonic, then two octaves of the scale going up. | A melody of your own on the pads, in key. Nothing in the file is a tune; that part is yours. |
| **Chord notes** | A file for each different chord, with eight notes that fit it. | Two files fill 16 pads. Play each over its chord. |

Drum hits, percussion and effect hits come as separate files in a folder of their own, each as long as it sounds and as loud
beside the others as the band has it. The row AS puts them into one file of equal slices instead; the effects make two,
one for the six short ones and one for the riser and the fall. Chord hits and lead notes start as one file and can be
had separately too.

Loops and chops go out **live** or to a **file**. Sessions, hits and notes are always files. A melody you
play during a live print is in it. The print is then saved too, with your line alone as a second file if
the melody has a chair of its own.

**Live** means the audio output, with your sampler listening. The band goes silent for two bars
while the screen counts down: ARM YOUR SAMPLER. The first beat arrives after clean silence, so
there is one obvious place to set the start point. If you want a count-in, four clicks come first and
the silence is at least a second.

**File** means a WAV, 44.1 kHz and 24-bit. The name says what is in it, for example
`soul_104_Cmaj_8bar.wav`. `prints.txt` in the same folder keeps the chords, key and tempo of
every file, for the day you find a good one and cannot remember what it was. The app
never overwrites a print.

Three rules hold for every print:

- **The lengths are exact.** The tempo is nudged by a sliver where needed (104 BPM becomes
  about 104.001), so that every bar and every slice is a whole number of samples.
- **It is the take you were hearing.** Same notes, same timing. Print it again tomorrow and you
  get the same audio.
- **If it is on, it prints.** Echo and room are in the audio, one-shots included. A muted player
  is left out of a loop. The drummer is in it unless you say otherwise.

| Chops, sixteen to the loop | One-shots, one to a slice |
|---|---|
| ![The Print page set to chops: 16 slices, with rows for drums, count-in and output and the length of the print](docs/images/print-chops.png) | ![The Print page set to drum hits: a separate file for each sound, and the folder they go to](docs/images/print-one-shots.png) |

## The band

Every style has a chord part, a bass line, a drum groove where the style wants one, and its own
idea of where the beat sits.

| | |
|---|---|
| **Soul and groove** | Soul, Funk, Modern R&B, Gospel, Disco, Boogie, Afrobeat, Afropop, Amapiano, Reggae |
| **Beats and dance** | Hip-hop, Trap, House, UK Garage, Jungle, Electro, Techno, Trance |
| **Jazz and blues** | Blues, Jazz, Manouche Jazz, New Orleans, Ragtime / Stride, Western Swing |
| **Rock and louder** | Rock, Surf, Punk, Emo, Shoegaze, Prog, Metal, Djent |
| **Pop** | Pop, City Pop, Synthwave |
| **Screens and calm** | Chiptune, Film Score, Ambient |
| **Roots and tradition** | Country, Bluegrass, Folk, Norteño, Latin / Bossa, Salsa, Cumbia, Reggaeton, Tango, Flamenco, Classical |

**Change a chord and everyone follows.** The players do not hold recorded phrases. They read the
harmony and work out their part from it, so a new chord or a new key moves the voicings and the
bass line together. Put your soul chords under the reggae band and they are reggae chords.

**Sections.** A loop of up to 32 bars can have a form, such as AABA. Write one section and the others start as copies
of it. A letter on the Stage shows where you are.

**Takes.** Select + Start asks for another one: same chords, same style, different choices. A take
is a fixed thing. It repeats exactly until you ask for the next. Some firmwares use Select + Start to
leave a program; there it closes the app instead.

**Players.** There are eight chairs. Put keys, bass, arp, lead, a pad or drums in any of them, or
nobody. Each player has a shelf of sounds sorted into families, and can sit on a different chip
from the rest of the band.

**Effects.** Three amounts for the whole band, and a switch. SPACE is echo and a room. TONE closes a filter and
adds dirt. PUMP makes the band dip where the kick falls. Each style sets its own; you turn them up or down.

| Who plays, and with what | SPACE, TONE and RAW CHIP |
|---|---|
| ![The PLAYERS row of the band page: the chairs of the band, with who sits in the chosen one and the sound that player has](docs/images/band-players.png) | ![The EFFECTS row of the band page, with SPACE, TONE and PUMP and the amount of each, and the RAW CHIP switch](docs/images/band-effects.png) |

## The chips

Six of these make their sound themselves; the only recordings in them are in two of the drum kits. Three
more play recordings: the 16-bit sampler one to a note, unpacked the way such a chip did it, the 32-bit
disc engine two at once in a hall, and the 64-bit cart engine short ones at half the rate. Each has its own
instruments and drums, and a look and a place of its own.

| Chip | How it sounds | How it looks |
|---|---|---|
| **8-bit** | 2A03-style pulses, triangle and noise. Thin, bright, cuts through anything. | Flat pixel blocks over the brick roofs of a town |
| **2-operator FM** | YM3812-style FM with half the operators and eight wave shapes. Reedy organs, buzzing basses, thin brass, hats made of its own noise. | Bands of colour in a cavern with a waterfall and torches |
| **16-bit FM** | 4-operator FM. Electric keys, brass, slap bass, bells with some bite. | Shaded petals before high arches over water |
| **16-bit sampler** | Short recordings squeezed into 4 bits. Pianos, strings, horns, guitars, and drummers in a room. | Shapes cut into slices, high over a map at dusk |
| **32-bit disc** | Two recordings to a note, drifting apart, in a large hall. Piano with strings, slow pads, stacked guitars, big drums. | Solids of flat triangles in a harbour at night |
| **64-bit cart** | Short, dull recordings mixed at half the rate, in a warm room. Wooden bars, clay flutes, cave choirs, soft basses. | Round shapes in soft light, islands in the sky |
| **Wavetable** | The modern one. Wide detuned chords, slow pads, a bass that growls. | A glowing landscape of waves |
| **6581-style** | Three oscillators into a resonant filter. Moving pulses, sync leads, acid lines. | 16 fixed colours, character cells, a city at night |
| **4-bit wave** | Four channels, with pulses and 32-step waves. Glassy bells, gritty basses. | One ink on pale paper, with hills and birds |

<p align="center">
  <img src="docs/images/stage-8bit.png" width="270" alt="The Stage with the 8-bit chip: a pixel flower in a blue sky over the brick roofs of a town, with the players as plain shapes below it.">
  <img src="docs/images/stage-2op.png" width="270" alt="The Stage with the 2-operator FM chip: a flower of nested colour bands in a cavern with a waterfall on the left and two torches on the right.">
  <img src="docs/images/stage-16bit.png" width="270" alt="The Stage with the 16-bit FM chip: a flower with shaded petals in front of a long bridge of arches over green water.">
  <img src="docs/images/stage-sampler.png" width="270" alt="The Stage with the 16-bit sampler: a flower whose petals are cut into slices, high over a map of land and sea at dusk.">
  <img src="docs/images/stage-disc.png" width="270" alt="The Stage with the 32-bit disc chip: a flower of flat triangles in a harbour at night, between stacked containers, two lamps and a crane.">
  <img src="docs/images/stage-cart.png" width="270" alt="The Stage with the 64-bit cart chip: a flower of softly lit round petals between green islands that float in the sky.">
  <img src="docs/images/stage-wave.png" width="270" alt="The Stage with the wavetable chip: a glowing flower over a landscape made of waves.">
  <img src="docs/images/stage-6581.png" width="270" alt="The Stage with the 6581-style chip: a flower built from character cells over a city at night, with a band of evening light behind the towers.">
  <img src="docs/images/stage-4bit.png" width="270" alt="The Stage with the 4-bit wave chip: a flower in dark ink on a pale screen, with striped hills, fir trees and birds.">
</p>

Four styles have a flower of their own on every chip: Metal, Classical, Disco and Bluegrass. The petals are
still the notes of the chord.

New songs on the five older chips start in **hardware mode**, which places the band the way such
chips did: chords hard left, pads and arps hard right, bass and drums in the middle. The echo is
one bright repeat. Each chip also passes through what its output did to the sound: channels that press
on each other, a converter with few or uneven steps, a dull or a leaning amplifier. The room and the TONE
filter are off in this mode, so TONE does nothing there and SPACE is only the echo. The RAW CHIP switch
on the EFFECTS row turns the mode off and on. The sampler, the disc chip, the cart
chip and the wavetable chip have no such mode: they have all of it.

## Playing it

The loop repeats exactly until you press something.

- **Mutes.** Hold L1 and each player shows the button that silences them.
- **Fills.** R2 plays a drum fill to the next bar. Keep holding for more.
- **Melody.** Hold R1 and the D-pad and face buttons become eight notes that fit the chord you
  hear, over three octaves. Chord notes are on the face buttons. Press Select meanwhile to freeze
  the buttons to the scale of the key, so that each keeps its note whatever the chord.
- **A MIDI keyboard.** Plug one in over USB: keys from middle C up play the melody, keys below it hold a chord
  for the whole band. New, and tested only with simulated keys so far.
- **Density.** D-pad Left and Right: sparse, groove, full.
- **Another take.** Select + Start, where the firmware does not keep that for leaving a program.

<p align="center">
  <img src="docs/images/melody.png" width="480" alt="The Stage while R1 is held: a strip of eight notes, four on the D-pad and four on the face buttons, with the chord they belong to.">
</p>

Play it during a live print and it is in the print. Your line alone is saved beside it as a file of
its own. If all eight chairs are taken and none is a lead, the melody shares the chords player's
chair, and while he is in the print only the print is saved. It is not saved with the song, and a file print holds only the band.

## Chords

Select + R1 opens the Chords screen. The face buttons hold the chords of the key: 1, 4, 5 and 6
first, 2, 3 and 7 on the second bank, with one borrowed chord beside them. Hold a D-pad direction
as you press for a 7th, a 9th, a sus or a dominant. Hold Select to borrow from the parallel key.
Undo goes back 64 steps.

The detail view is for people with opinions about the fifth. Each chord has:

- a root, and a triad: major, minor, diminished, augmented, sus2, sus4 or a power chord
- a sixth or a seventh, and added notes up to the 13th, with flat and sharp 9, sharp 11 and flat 13
- a fifth you can leave out, a bass note of its own, and a length from a 16th to 32 bars

Nine modes in twelve keys, up to 32 chords, up to 32 bars.

If you would rather choose than write, there are 368 progressions written for the styles and 48
general ones. Songs save as text files you can read.

| Every part of a chord | Progressions to flip through |
|---|---|
| ![The chord detail view: a line with key, mode, bars and form, then a row for each chord with its root, triad, 7th, added notes, fifth, bass, length and part](docs/images/chord-detail.png) | ![The CHORDS row of the band page, where you flip between your own chords and the progressions written for the style](docs/images/band-chords.png) |

## What it will not do

- **No timeline and no song arranger.** One loop, up to 32 bars.
- **No drum programming.** You pick a drummer. The beat is yours to make, on the sampler. In styles that have
  one, Select + Up asks for a plainer drummer who plays the same bar all the way, to leave room for it.
- **No mixing or mastering tools.**
- **No chopping.** It cuts equal slices and stops there.

Your sampler does all of this already, and you know where the buttons are. sidecartridge makes the
thing worth sampling. The sampler makes the beat.

## Who it is for

- Sampler owners who want chords and basslines to chop, and do not play keys.
- People who make music away from a computer.
- Handheld owners who are curious about music, and anyone who likes the sound of old chips.

## Try it

### Windows

You need Visual Studio 2022 with the C workload and CMake 3.20 or newer. SDL2 is fetched for you.

```sh
cmake -S . -B build/win -G "Visual Studio 17 2022" -A x64 -DSC_FETCH_SDL2=ON
cmake --build build/win --config Release
build/win/platform/Release/sidecartridge.exe
```

### Linux

```sh
sudo apt-get install build-essential cmake ninja-build libsdl2-dev
cmake -S . -B build/linux -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/linux
build/linux/platform/sidecartridge
```

### On a handheld

`bash packaging/build-port.sh` builds a PortMaster package, `build/sidecartridge.zip`. It needs
Docker.

The app needs a 64-bit ARM handheld with a firmware that runs PortMaster and a screen of 640x480 or
more. It is developed on an H700-based handheld running Knulli, the slowest chip we aim at, so
anything faster should have room to spare. That one device is the only one tested so far; reports
from others are welcome.

[docs/device-testing.md](docs/device-testing.md) covers installing, and
[docs/build.md](docs/build.md) has every build in detail.

### Without the app

`sc_render` is the same engine on the command line. On Linux, drop `Release/` and `.exe` and use
`build/linux`. Unlike the app it replaces a file of the same name, and the names it makes leave out options
such as `--tape`: to keep both versions, give each its own `-o` or `--out-dir`.

```sh
# Chips, instruments, styles and progressions
build/win/tools/render/Release/sc_render.exe --list

# Two loops of soul on the FM chip
build/win/tools/render/Release/sc_render.exe --style soul --engine fm --sounds --drums --loops 2 -o build/soul.wav

# The loop in 16 equal slices
build/win/tools/render/Release/sc_render.exe --style soul --sounds --drums --print chop --regions 16 --out-dir build

# One file per player; together they add up to the loop
build/win/tools/render/Release/sc_render.exe --style soul --sounds --drums --print stems --out-dir build

# The same band, off a worn tape and a dusty record
build/win/tools/render/Release/sc_render.exe --style soul --sounds --drums --tape 50 --vinyl 30 -o build/worn.wav
```

The drummer sits out here unless you add `--drums`. Stems, tape and vinyl are on the command line
only for now.

## Controls

Face buttons are named by position, because the printed letters differ between devices.

| Button | On the Stage | Keyboard |
|---|---|---|
| Start | Play or stop | Enter |
| L1 | Tap: band page. Hold: mute players | Q |
| R1 | Tap: Print page. Hold: melody | P |
| R2 | Drum fill | O |
| D-pad Up / Down | Tempo | Arrows |
| D-pad Left / Right | How busy the band is | Arrows |
| Select + R1 | Chords screen | Tab + P |
| Select + L1 | Everyone back in | Tab + Q |
| Select + Start | New take (some firmwares close the app on it) | Tab + Enter |
| Select + Left / Right | Plainer or richer chords | Tab + arrows |
| Select, held | Help for the screen you are on | Tab |
| Menu + Start | Quit | Escape |

The face buttons are I, J, K and L on the keyboard. A game controller works too.
[docs/controls.md](docs/controls.md) lists every button on every screen.

## Questions

**Does it sync to my sampler?**
No. A MIDI keyboard can play the band, but there is no MIDI clock. The tempo is on the screen and in the file name, and the
bars are exact: set the sampler to the same number and they line up.

**Can I use what I print in a release?**
The software is under the MIT License, and nothing in it makes a claim on the audio you print. The
recordings behind the two sampled drum kits were dedicated to the public domain. That is what the
licence files say; it is not legal advice.

**Do I need the handheld?**
No. The desktop build is the same app with the same screens. The handheld fits beside the sampler.

**Do I need the sampler?**
No. It plays through the normal sound output, and a loop you can mute, fill and solo over is a
decent way to miss a train stop. The prints are ordinary WAV files.

**Why is there no arranger?**
Because you have one. Every hour spent on an arranger here would make a worse copy of it.

## How it is built

Three layers, with dependencies in one direction.

- `core/` is the engine: a C11 library with no SDL, no operating system calls and no file access.
  The audio thread never allocates memory or takes a lock.
- `platform/` is the SDL2 app: windows, input, sound devices and files.
- `tools/render/` is the command-line renderer, on the same public API as the app.

The engine is deterministic. Every choice a player makes is computed from the take and the position
in the loop, so repeats and new renders match, and the tests check it. Every pull request is built and
tested on Windows, Linux and, under emulation, aarch64.

Good places to start reading: the [chord model](docs/design/chord-model.md), the
[song file](docs/design/song-file.md) and the [design constraints](docs/design/constraints.md).

## Contributing

Bug reports, device reports and ideas are welcome. Code is by arrangement: small fixes directly,
anything larger after a word in an issue. [CONTRIBUTING.md](CONTRIBUTING.md) says how.

One rule catches people out: nothing in this repository names a brand or a commercial product,
apart from the software needed to build and run it and required licence notices.
[tools/brandcheck](tools/brandcheck/README.md) checks for it.

## Credits and licence

[third_party/samples](third_party/samples/README.md) has the rule for recordings that may be
bundled and where each one came from. Credits are in
[CREDITS.md](third_party/samples/CREDITS.md).

MIT License. See [LICENSE](LICENSE).
