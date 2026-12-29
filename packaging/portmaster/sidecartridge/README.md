## Notes

sidecartridge is an open-source, chords-first music instrument with chip-style sound
engines, made to be recorded into a hardware sampler.

This is an early build. A band plays your chords, or built-in progressions, in the style you
pick, on the sound chip you pick. The app opens on a start screen: START goes on with the band you hear,
CONTINUE your last song as you left it, LOAD shows your saved songs, NEW is a blank song on the
Chords screen, EXIT closes the app. TITLE on the SONG row brings you back here. Every cartridge is a sound chip and plays a loop in a style it drew when the app started;
the style's name is on it. After four bars the next one comes, or press L1 and R1, and then
it stays. START keeps the style, chords, tempo and chip you hear, NEW takes the chip, a saved song has its own.
For a silent start screen set `title_sound = 0` in `conf/sidecartridge.cfg`. The D-pad chooses, any
other button goes. CONTINUE and LOAD are only there once
there are songs. Hold Select on the Stage for a list of buttons.

Thanks to the sidecartridge contributors for creating it, and to the PortMaster team for
the launcher, controller mapping and packaging tools it relies on.

The log is written to `log.txt` in the port folder, and every button press is recorded
with a microsecond timestamp in `conf/input-log.csv`.

File prints are saved as WAV files in the `prints` folder in the port folder. An older file is
never replaced.

Songs are kept in the `songs` folder in the port folder, one small text file each. What you play
after START is not kept until you choose SAVE on the SONG row. From then on, and with every other
song, it saves itself a moment after a change, before you go to another one and when you quit. A song you
delete moves to `songs/deleted`; delete it there to be rid of it. To keep your songs safe, copy
the `songs` folder; files copied into it are in the list the next time you open it.

On the Chords screen the face buttons put in chords, up to 32 of them and 32 bars. It shows sixteen
at a time and turns the page as you go on. A new chord is as long as the one before it. A Select tap
opens the chord detail: every part of a chord and its LENGTH, and on the top line KEY, MODE and BARS.
Hold South and press Up or Down to change what is lit; on BARS that makes the whole loop twice as
long or half, every chord with it. R2 undoes anything.

Every song is a progression too: CHORDS on the SONG row takes the chords of another song and keeps
your band. To bring in chords from a computer, type them into a text file, name it something like
`harbour.song` and put it into the `songs` folder:

```
sidecartridge song 1.0
# lines like this one are notes for yourself
name = Harbour lights
tempo = 92
key = D minor

[chords]
# the step of the scale, then whatever is not a plain chord of the key
chord = 1 seventh=key                    # Dm7, one bar
chord = 6 seventh=maj7                   # Bbmaj7
chord = 4 length=8                       # Gm, half a bar: 16 is a whole one
chord = 5 triad=maj seventh=b7 length=8  # A7
chord = 1

end
```

Open it and the ready band plays it. A file that cannot be read stays in the list with the reason
and the line. If it says "rename to .song", the computer has hidden a second ending: the file is
really called `harbour.song.txt`. All that can stand in a file is in `docs/design/song-file.md` in the
source repository.

Every print saved as a file also gets a line in `prints/prints.txt`: its name, the chords, key, tempo,
bars, and how many loops, takes or slices. The bars in a file's name are those of the whole file: two
loops of four bars are `8bar`.

With `capture_prints = 1` in the config file, every live print is also kept as a WAV file in
the `captures` folder: what was sent to the sound output, the silence before the downbeat
included.

When you change the volume, the app shows it for a moment, and says MAXIMUM at 100%. The Print page has
it beside LIVE: below 100% a live print reaches your sampler quieter. `volume_readout = 0` in the config
file switches the readout off.

Optional settings go in `conf/sidecartridge.cfg`; copy `sidecartridge.cfg.example` there
and edit it (audio output device, sample rate, buffer size, face-button swap).

While the app runs, the launch script keeps the processor at full speed so that the sound does not
crackle, and puts the firmware's own setting back when the app ends. That costs some battery;
`full_speed = 0` in the config file turns it off.

With `debug = 1` in the config file the app opens on a test readout of audio and button timing,
and a Select tap switches between it and the Stage. The rows marked "test readout" below are
for that; without the setting no button leads there.

## Controls

| Button | Action |
|--|--|
| Start screen: D-pad | Choose START, CONTINUE, LOAD, NEW or EXIT |
| Start screen: L1 / R1 | Plug in another chip and hear it; START goes on with it |
| Start screen: any other button | Do it |
| Start | Play / stop |
| South, West, North, East | Play one note of the first chord while held |
| D-pad Up / Down | Tempo up / down by 1 BPM; held, it runs on, faster and faster. The number moves at once, the band from the next bar |
| D-pad Left / Right | How much the band plays; without a style, the tone of the chords part |
| L1 / R1 (test readout) | Previous / next band style |
| Select (tap, with `debug = 1`) | Switch between the test readout and the Stage |
| L2 / R2 (test readout) | Step through the sound outputs: system default, then each listed device |
| Menu + Start | Quit |
| Select + Start | New take: the band plays the same chords differently |
| Select + Left / Right | Plainer / richer chords |
| Select + Up | Drummer in or out |
| Select + Down | The next of the style's own progressions, with its feel |
| Select + R1 | The Chords screen, to write your own; and back |
| Select + L1 / R1 (test readout) | Test tone, silence or the band |
| Select (hold) | Help: every button of the current screen |

The Stage shows its main buttons along the bottom, also while it plays. Hold Select for half
a second on any screen after the start screen for a help page with every button of that screen;
any button closes it. The start screen names its buttons along the bottom.

On the Stage, tapping L1 opens the band: one page with six rows, SONG, CHIP, STYLE,
CHORDS, PLAYERS and EFFECTS. The music keeps playing and every change is heard from the next bar on. The page
opens on the row used last.

| Button | Action |
|--|--|
| L1 (tap) | Open the band page; close it again |
| L1 (hold) + D-pad or a face button | Mute or unmute a player at once; the button to press shows under each one |
| R1 (tap) | Open the Print page; close it again |
| R1 (hold) + D-pad or a face button | Play a melody: chord notes on the face buttons, the notes between on the D-pad |
| R1 (hold) + L1 / L2 | The melody an octave up / down while held |
| R1 (hold) + Select | Freeze the melody: the scale of the key in a row, D-pad then face buttons, the same over every chord. Again: back to the notes of each chord |
| R2 | On the Stage: drum fill to the next bar; keep holding for more |
| Select + L1 | Everyone back in, no fill |
| Band page: Up / Down | Go to another row |
| SONG: Left / Right, then South | Choose what to do with the song, then do it (below) |
| CHIP: Left / Right | Swap the chip for the whole band. From old to new: 6581 style, 8-bit, 4-bit wave, 2-operator FM, 16-bit FM, 16-bit sampler, 32-bit disc, 64-bit cart, wavetable |
| STYLE: Left / Right | Flip through the styles; hold to keep flipping |
| STYLE: L2 / R2 | To the family of styles before / after |
| STYLE: West | The style's next feel; chords and tempo stay |
| STYLE: South / North | Busier / calmer: full, groove or sparse |
| CHORDS: Left / Right | Your own chords, then the style's progressions, each with the feel it was written for |
| CHORDS: South | The list of all chords |
| CHORDS: North | The Chords screen, to write your own |
| CHORDS: West | The chords and the feel from before you flipped |
| PLAYERS: Left / Right | Pick a chair |
| PLAYERS: South / North | Change who sits there, or leave it empty |
| PLAYERS: West | Another sound for that player; hold to go through them |
| PLAYERS: L2 (tap) / R2 | To the family of sounds before / after |
| PLAYERS: L2 (hold) | Another chip, for that player alone |
| EFFECTS: Left / Right | Pick an effect: SPACE, TONE or PUMP, or the RAW CHIP switch |
| EFFECTS: South / North | More / less of it; RAW CHIP on / off |
| EFFECTS: West | As much as the style has |
| Band page: East | Close it |

On the SONG row:

| Choice | What it does |
|--|--|
| OPEN | The list of saved songs, the newest first. South opens one, West deletes one (it asks first), R2 brings the last deleted one back, East goes back |
| SAVE | Saves now, into the song's own file |
| COPY | Saves a copy and goes on in the copy |
| NEW | A blank song on the Chords screen; the one you had is saved first. A band you never saved is lost: you are told once |
| CHORDS | Other chords for the same band: "empty", your songs, then the built-in progressions in groups. Left and Right go from group to group, South takes the chords, R2 undoes that. Key and tempo stay |
| NAME | Another name: Up and Down change a letter, Left and Right go along, West takes a letter out, South keeps it, East leaves it as it was |
| TITLE | The band stops at once and the start screen comes back; your song is saved first and CONTINUE goes on with it. A band you never saved is lost: you are told once. Not while a print is being made |

The melody has the sound of the player in the lead's chair (number 4 at the start): pick that
chair and press West to change it.

On the Print page Up and Down choose a row and Left and Right change it.

| Row | Choices |
|--|--|
| WHAT | Loop, chops, a session of takes, drum hits, chord hits, effect hits, lead notes, chord notes |
| LOOPS, SLICES or TAKES | How many |
| AS | For one-shots, in the same place: SEPARATE is a file for every sound, ONE FILE is equal slices |
| DRUMS | The drummer in or out of the print |
| COUNT-IN | Four clicks before a live print. Arm the sampler in the silence after them |
| TO | Live, for a sampler to record, or a file |

South prints. A live print starts with silence: arm your sampler while the screen counts down.
Start stops it. Hold R1 and play, and your melody is in the print. While you hold R1, L1 and L2 move it an
octave and Select freezes it to the key or lets it go; every other button does nothing.
A note you strike just before the first beat and hold starts on the beat. Afterwards `prints` has the
print as you heard it and, beside it, your line alone (`..._lead.wav`), as long and in step. If all
eight chairs are taken and none is a lead, the melody shares the chords player's chair, and while he
is in the print only the print is saved. A print you stop is kept up to its last
whole bar. If you play nothing there are no files. Players you have muted are left out. East or a tap of R1 closes the page.

The last five choices of WHAT are one-shots, always files. Drum hits and effect hits start as SEPARATE:
a folder in `prints` with a WAV for every sound, numbered (`soul_90_Cmin_drum/01-kick_90_Cmin.wav`), never
more than 16 to a folder. They keep the balance they have in the band. Chord hits and lead notes start as
ONE FILE. Left or Right on the row AS changes it.

EFFECT HITS are eight sounds of the chip in the lead's chair: zap, chirp, tick, burst, two that only this
chip has, and a riser and a fall that last one bar. As ONE FILE they are two files, because the last two are
longer. West plays them one after another, with the effects that are on, as they will be in the files. The
band is silent meanwhile; West again or any other button brings it back.

The two with
notes are for playing a melody of your own on the sampler's pads, in the sound you have on R1:

- LEAD NOTES: one file of 16 slices going up. The first is the low tonic of the key, the other 15 are
  two octaves of the scale.
- CHORD NOTES: a file for each different chord, 8 slices each: the notes of the chord from low to high,
  then what else goes well with it, then the chord's own again an octave higher. The name has the
  chord and its place in the progression (`soul_112_Cmaj_8sl_02-Fadd9.wav`; sharp chords are written as
  flats). Two files fill 16 pads.

On the sampler, load a file of slices and chop it into equal regions, as many as the name says before `sl`.

A tap is a press shorter than a quarter of a second with no other button in between; set
`tap_ms` in the settings file if that does not suit your hands.

## Compile

```shell
# From the source repository, on a machine with Docker:
bash packaging/build-port.sh
# Produces build/sidecartridge.zip (install zip) and build/port/ (repository layout).
```

See `docs/build.md` in the source repository for desktop builds.
