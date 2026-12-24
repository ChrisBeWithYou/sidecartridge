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
| D-pad Left / Right | Tone of the chords part down / up |
| L1 / R1 | Test mode: off, 1 kHz tone at -12 dBFS, silence (not used yet on the Stage) |
| Select (tap) | Switch between the debug readout and the Stage, where the chord and the players move with the music |
| L2 / R2 | Step through the sound outputs: system default, then each listed device |
| Menu + Start | Quit |
| Select + Start | New take: the band plays the same chords differently |

## Compile

```shell
# From the source repository, on a machine with Docker:
bash packaging/build-port.sh
# Produces build/sidecartridge.zip (install zip) and build/port/ (repository layout).
```

See `docs/build.md` in the source repository for desktop builds.
