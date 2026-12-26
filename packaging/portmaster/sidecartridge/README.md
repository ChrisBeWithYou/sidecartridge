## Notes

sidecartridge is an open-source, chords-first music instrument with chip-style sound
engines, made to be recorded into a hardware sampler.

This is an early build. A band plays built-in chord progressions in the style you pick, on
an 8-bit, a 16-bit FM or a modern wavetable sound chip. The app opens on a
start screen; press any button and the band plays on the Stage, which shows the chord and the
players. Hold Select there for a list of buttons.

Thanks to the sidecartridge contributors for creating it, and to the PortMaster team for
the launcher, controller mapping and packaging tools it relies on.

The log is written to `log.txt` in the port folder, and every button press is recorded
with a microsecond timestamp in `conf/input-log.csv`.

File prints are saved as WAV files in the `prints` folder in the port folder. An older file is
never replaced.

With `capture_prints = 1` in the config file, every live print is also kept as a WAV file in
the `captures` folder: what was sent to the sound output, the silence before the downbeat
included.

Optional settings go in `conf/sidecartridge.cfg`; copy `sidecartridge.cfg.example` there
and edit it (audio output device, sample rate, buffer size, face-button swap).

With `debug = 1` in the config file the app opens on a test readout of audio and button timing,
and a Select tap switches between it and the Stage. The rows marked "test readout" below are
for that; without the setting no button leads there.

## Controls

| Button | Action |
|--|--|
| Any button on the start screen | Go to the Stage, and the band starts |
| Start | Play / stop |
| South, West, North, East | Play one note of the first chord while held |
| D-pad Up / Down | Tempo up / down (takes effect at the next bar) |
| D-pad Left / Right | How much the band plays; without a style, the tone of the chords part |
| L1 / R1 (test readout) | Previous / next band style |
| Select (tap, with `debug = 1`) | Switch between the test readout and the Stage |
| L2 / R2 (test readout) | Step through the sound outputs: system default, then each listed device |
| Menu + Start | Quit |
| Select + Start | New take: the band plays the same chords differently |
| Select + Left / Right | Plainer / richer chords |
| Select + Up | Drummer in or out |
| Select + Down | Other chords |
| Select + L1 / R1 (test readout) | Test tone, silence or the band |
| Select (hold) | Help: every button of the current screen |

The Stage shows its main buttons along the bottom, also while it plays. Hold Select for half
a second on any screen after the start screen for a help page with every button of that screen;
any button closes it. On the start screen every button starts the band.

On the Stage, tapping L1 opens the band: one page with four rows, CHIP, STYLE, BUSY and
PLAYERS. The music keeps playing and every change is heard from the next bar on. The page
opens on the row used last.

| Button | Action |
|--|--|
| L1 (tap) | Open the band page; close it again |
| L1 (hold) + D-pad or a face button | Mute or unmute a player at once; the button to press shows under each one |
| R1 (tap) | Open the Print page; close it again |
| R1 (hold) + D-pad or a face button | Play a melody: chord notes on the face buttons, the notes between on the D-pad |
| R1 (hold) + L1 / L2 | The melody an octave up / down while held |
| R2 | Drum fill to the next bar; keep holding for more |
| Select + L1 | Everyone back in, no fill |
| Band page: Up / Down | Go to another row |
| CHIP: Left / Right | Swap the chip: another sound engine for the whole band |
| STYLE: Left / Right | Flip through the styles; hold to keep flipping |
| BUSY: Left / Right | How much the band plays: sparse, groove, full |
| PLAYERS: Left / Right | Pick a chair |
| PLAYERS: South / North | Change who sits there, or leave it empty |
| PLAYERS: West | Another sound for that player; hold to go through them |
| Band page: East | Close it |

The melody has the sound of the player in the lead's chair (number 4 at the start): pick that
chair and press West to change it.

On the Print page Up and Down choose a row and Left and Right change it.

| Row | Choices |
|--|--|
| WHAT | Loop, chops, a session of takes, drum hits, chord hits |
| LOOPS, SLICES or TAKES | How many |
| DRUMS | The drummer in or out of the print |
| COUNT-IN | Four clicks before a live print. Arm the sampler in the silence after them |
| TO | Live, for a sampler to record, or a file |

South prints. A live print starts with silence: arm your sampler while the screen counts down.
Any button stops it. Players you have muted are left out. East or a tap of R1 closes the page.

A tap is a press shorter than a quarter of a second with no other button in between; set
`tap_ms` in the settings file if that does not suit your hands.

## Compile

```shell
# From the source repository, on a machine with Docker:
bash packaging/build-port.sh
# Produces build/sidecartridge.zip (install zip) and build/port/ (repository layout).
```

See `docs/build.md` in the source repository for desktop builds.
