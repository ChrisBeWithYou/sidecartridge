## Notes

sidecartridge is an open-source, chords-first music instrument with chip-style sound
engines, made to be recorded into a hardware sampler.

This is the milestone 1 hardware test build. It plays a short demo loop, plays live notes
from the face buttons and shows a debug readout: audio driver, buffer size and callback
timing, output level meters, the screen size and cell grid, and button timing.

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

On the Stage, tapping L1 opens the band. The music keeps playing and every change is heard
from the next bar on:

| Button | Action |
|--|--|
| L1 (tap) | Open the cartridge; close whatever is open |
| L1 (hold) + D-pad or a face button | Mute or unmute a player; the button to press shows under each one |
| Cartridge: Left / Right | Swap the cartridge: another sound engine for the whole band |
| Cartridge: Up | How much the band plays: sparse, groove, full |
| Cartridge: Down or South | On to the chairs |
| Chairs: Left / Right | Pick a chair |
| Chairs: Up / Down | Change who sits there, or leave it empty |
| Chairs: South | On to the crate of styles |
| Crate: Left / Right | Flip through the styles; hold to keep flipping |
| Crate: South | Take the style to the Stage |
| East | Back one step |

A tap is a press shorter than a quarter of a second with no other button in between; set
`tap_ms` in the settings file if that does not suit your hands.

## Compile

```shell
# From the source repository, on a machine with Docker:
bash packaging/build-port.sh
# Produces build/sidecartridge.zip (install zip) and build/port/ (repository layout).
```

See `docs/build.md` in the source repository for desktop builds.
