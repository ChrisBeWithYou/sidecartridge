# sidecartridge

Working title. A chords-first music instrument for H700-based Linux handhelds, installed
through PortMaster, with desktop builds. Its output is made to be recorded by a hardware
sampler.

Status: early. The current build is a hardware test. It plays a demo loop on a chip-style
sound engine and shows a debug readout of audio timing, levels and button timing.

- `core/`: the sound engine, a C11 library with no SDL or OS calls.
- `platform/`: the SDL2 application.
- `tools/render/`: renders a loop to a WAV file.
- `packaging/`: the handheld build and the PortMaster package.
- `docs/build.md`: how to build on Windows, Linux and for the handheld.
- `docs/device-testing.md`: how to install and test on a handheld.
- `docs/design/constraints.md`: the input and screen limits every design works within.

Builds are tested on real hardware.

Licensed under the MIT License. See `LICENSE`.
