## Notes

sidecartridge is an open-source, chords-first music instrument with chip-style sound
engines, made to be recorded into a hardware sampler.

This is an early build. A band plays built-in chord progressions in the style you pick, on
an 8-bit or a 16-bit FM sound chip. The Stage screen shows the chord and the players; a
test readout shows audio and button timing. Hold Select on any screen for a list of buttons.

Thanks to the sidecartridge contributors for creating it, and to the PortMaster team for
the launcher, controller mapping and packaging tools it relies on.

The log is written to `log.txt` in the port folder, and every button press is recorded
with a microsecond timestamp in `conf/input-log.csv`.

Optional settings go in `conf/sidecartridge.cfg`; copy `sidecartridge.cfg.example` there
and edit it (audio output device, sample rate, buffer size, face-button swap).

## Controls

| Button | Action |
|--|--|
| Start | Play / stop the demo loop |
| South, West, North, East | Play one note of a chord while held |
| D-pad Up / Down | Tempo up / down (takes effect at the next bar) |
| D-pad Left / Right | How much the band plays; without a style, the tone of the chords part |
| L1 / R1 (debug readout) | Previous / next band style |
| Select (tap) | Switch between the debug readout and the Stage, where the chord and the players move with the music |
| L2 / R2 (debug readout) | Step through the sound outputs: system default, then each listed device |
| Menu + Start | Quit |
| Select + Start | New take: the band plays the same chords differently |
| Select + Left / Right | Plainer / richer chords |
| Select + Up | Drummer in or out |
| Select + Down | Other chords |
| Select + L1 / R1 (debug readout) | Test tone, silence or the band |
| Select (hold) | Help: every button of the current screen |

The Stage shows its main buttons along the bottom, also while it plays. Hold Select for half
a second on any screen for a help page with every button of that screen; any button closes it.

On the Stage, tapping L1 opens the band: one page with four rows, CHIP, STYLE, BUSY and
PLAYERS. The music keeps playing and every change is heard from the next bar on. The page
opens on the row used last.

| Button | Action |
|--|--|
| L1 (tap) | Open the band page; close it again |
| L1 (hold) + D-pad or a face button | Mute or unmute a player; the button to press shows under each one |
| Band page: Up / Down | Go to another row |
| CHIP: Left / Right | Swap the chip: another sound engine for the whole band |
| STYLE: Left / Right | Flip through the styles; hold to keep flipping |
| BUSY: Left / Right | How much the band plays: sparse, groove, full |
| PLAYERS: Left / Right | Pick a chair |
| PLAYERS: South / North | Change who sits there, or leave it empty |
| Band page: East | Close it |

A tap is a press shorter than a quarter of a second with no other button in between; set
`tap_ms` in the settings file if that does not suit your hands.

## Compile

```shell
# From the source repository, on a machine with Docker:
bash packaging/build-port.sh
# Produces build/sidecartridge.zip (install zip) and build/port/ (repository layout).
```

See `docs/build.md` in the source repository for desktop builds.
