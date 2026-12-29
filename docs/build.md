# Building sidecartridge

One CMake project builds the core library, the tests, the offline renderer and the SDL2
application (`sidecartridge`). CMake 3.20 or newer is required.

| Option | Default | Meaning |
|---|---|---|
| `SC_BUILD_APP` | ON | Build the SDL2 application in `platform/` |
| `SC_BUILD_TOOLS` | ON | Build `sc_render`, and `sc_prog_read` for `tools/bandgen/` |
| `SC_BUILD_TESTS` | ON | Build and register the tests |
| `SC_FETCH_SDL2` | OFF | Download SDL2 2.32.10 (pinned by SHA-256) and link it statically |
| `SC_WERROR` | OFF | Treat warnings as errors |

## Windows

Needs Visual Studio 2022 (C workload) and CMake. SDL2 is downloaded during configure.

```sh
cmake -S . -B build/win -G "Visual Studio 17 2022" -A x64 -DSC_FETCH_SDL2=ON
cmake --build build/win --config Release
ctest --test-dir build/win -C Release
build/win/platform/Release/sidecartridge.exe --self-test-quiet
```

The executable is self-contained, with SDL2 linked in. It is a console program, so its
log appears in the terminal. `--self-test` plays the demo through the speakers for two
seconds. `--self-test-quiet` runs the same test and measures everything, but sends
silence to the device. Use the quiet form for automated checks.

## Linux desktop

```sh
sudo apt-get install build-essential cmake ninja-build libsdl2-dev
cmake -S . -B build/linux -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/linux
ctest --test-dir build/linux
build/linux/platform/sidecartridge --self-test-quiet
```

MIDI keyboards are read through the kernel's sequencer, `/dev/snd/seq`, with plain system calls; no
ALSA library or package is needed. On Windows it is WinMM, on macOS nothing yet.

Without a system SDL2, add `-DSC_FETCH_SDL2=ON`. For a check without a screen or sound
card, set `SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=disk SDL_DISKAUDIOFILE=self-test.raw` (some builds of SDL refuse
`/dev/null`).

`bash tools/ci/linux-local.sh` runs the hosted Linux job in a container before a push: its system and
compiler, `-Werror`, the build and the tests. A newer compiler warns about more than the handheld's, so
a branch that builds for the handheld can still fail there. `--keep-going` shows the errors of every
file at once, `--jobs N` runs tests side by side. The system is named in `tools/ci/linux.Dockerfile`.

macOS should work with an SDL2 from a package manager or with `-DSC_FETCH_SDL2=ON`,
but nobody has built it yet.

## Useful app options

`--help` lists every option. These are the ones used most in testing:

- `--list-audio`: lists the audio drivers and output devices.
- `--audio-device NAME|INDEX`: picks the output device by name, part of a name, or
  index.
- `--audio-driver NAME`: picks the audio driver.
- `--rate 48000|32000`: sets the sample rate.
- `--buffer N`: sets the requested buffer size in frames.
- `--size WxH`: sets the window size on the desktop. Use it to imitate 640x480, 720x480,
  720x720, 1024x768, 1280x720 or larger screens.
- `--cell N`: forces the cell size and keeps the picture from being enlarged.
- `--edge-margin N`: keeps the picture N percent (0 to 10) inside the screen on each side, for
  a TV that cuts off the edges. Config key `edge_margin`.
- `--face-swap`: swaps the face-button layout.
- `--style ID`: starts with a band style instead of the plain demo. On the debug screen
  L1/R1 step through the styles; the bottom lines of that screen list the other band
  controls.
- `--fast-input`: reads buttons every millisecond instead of once per frame. It turns
  vsync off, so the picture may tear. Not yet tried on a handheld.
- `--log-input FILE`: writes a button timing log. Every message of a MIDI keyboard then goes to
  the app's own log too, in the lines that start with `midi:`.
- `--midi`, `--no-midi`: listens for USB MIDI keyboards or not. Without either it does, except in
  self-tests and scripts. Config key `midi`.
- `--midi-audio-devices`: also plays notes from devices that carry sound as well, such as a hardware
  sampler with its pads; they are ignored otherwise. Config key `midi_audio_devices`. Both are read
  when the app starts.
- `--script FILE` also takes the bytes of a keyboard that is not there: `1500 90 3C 64` presses middle C
  after 1.5 seconds, `2000 gone` pulls the plug. `platform/tests/midi_pages.txt` is an example,
  `midi_chords.txt` another that holds chords, also in a
  live print; the tests `midi_script` and `midi_chords` run them. The lines that start with `play:` say
  what was made of the keys: the chord, how long after its first key it was posted, and when it was
  heard; for a note the frame it was posted for and the one it sounded at. With
  `SDL_AUDIODRIVER=dummy` the times of a script count the sound that was rendered, not the wall clock,
  and the sound waits for the script: every press is at the same frame on every machine, however slow.
- `--volume-readout`, `--no-volume-readout`: shows the output's volume at the left edge for a second and a
  half when it changes, where the system's sound server tells it (default on). Config key `volume_readout`. The
  volume buttons belong to the system: the app only notices. The Print page says the volume beside LIVE
  either way. Self-tests and scripts do not ask the system. A script says it instead: `1500 volume 62`, also
  `volume 40 62` (two channels), `volume muted`, `volume unmuted` and `volume output 40` (another output).
  The first line is how loud it was before and shows nothing. `platform/tests/volume_pages.txt` takes
  pictures of it on every screen.
- `--capture-prints`: also keeps every live print as a WAV file in `captures/` beside the
  program (`--captures-dir DIR` for another folder): what was sent to the sound output,
  silence included. Config key `capture_prints`.
- Config key `full_speed`, no option: on a handheld the launch script keeps the processor at full speed
  while the app runs, because the firmware's setting can slow it down between two bursts of sound work and
  make a block late. It costs some battery, how much is not measured yet. 0 turns it off. The app only
  checks the value; on a desktop it does nothing.
- `--self-test`, `--self-test-quiet`, `--self-test-seconds S`, `--screenshot FILE.bmp`:
  run the self-test.

The same settings can go in `conf/sidecartridge.cfg` or `./sidecartridge.cfg`, one
`key = value` per line. The example is
`packaging/portmaster/sidecartridge/sidecartridge/sidecartridge.cfg.example`.

The log reports the audio driver and the buffer SDL actually granted. If the device
prefers a different sample rate, the app reopens it at the requested rate, lets SDL
convert, and says so in the log. When the app quits or a self-test ends, the output
fades out over 20 ms before the device closes.

## Handheld (aarch64 Linux, PortMaster)

Needs Docker. From Git Bash on Windows, or any Linux or macOS shell:

```sh
bash packaging/build-port.sh
```

The script:

1. builds the image in `packaging/docker/aarch64.Dockerfile`: Debian bullseye (glibc
   2.31) with the arm64 cross compiler, bullseye's `libsdl2-dev:arm64` (SDL 2.0.14),
   qemu user emulation and shellcheck. Packages come from a fixed date on
   snapshot.debian.org, because bullseye's support has ended and its packages are leaving
   the live mirrors (the live security mirror already returns 404 for some of them).
2. cross-compiles with `packaging/toolchains/aarch64-linux-gnu.cmake` and `-Werror`.
3. runs every test as an aarch64 binary under qemu.
4. checks the ELF: architecture, the libraries it needs, and the highest glibc symbol
   version it needs, which must equal `min_glibc` in `port.json`.
5. runs `--self-test-quiet` under qemu with dummy video and file audio. This is a smoke
   test only; timing figures under emulation mean nothing.
6. runs `shellcheck -S error` on the launch script and rejects CRLF line endings and
   symlinks.
7. assembles `build/port/sidecartridge/` (the layout the PortMaster repository uses)
   and `build/sidecartridge.zip` (the install layout).

Current results:

- `ELF 64-bit LSB pie executable, ARM aarch64`.
- Needs only `libSDL2-2.0.so.0`, `libm.so.6` and `libc.so.6`.
- Highest glibc symbol is `GLIBC_2.17`.

### Why it is built this way

- **Old glibc.** A binary runs only where glibc is at least as new as the one it was
  built against. PortMaster builds on Ubuntu 22.04 (glibc 2.35) and suggests 20.04
  (2.31) to reach older firmwares [1]. Bullseye's 2.31 matches the latter, and the
  binary's symbols need only 2.17.
- **SDL2 linked dynamically, never bundled.** Each firmware ships its own patched SDL2
  and GPU driver. PortMaster's rules forbid bundling or static-linking SDL2, libc or GL
  [2]. Building against SDL 2.0.14 headers also limits the code to API older than SDL
  2.26.2, the version PortMaster's build guide uses [1]. Newer firmware SDL2 versions
  therefore have everything it calls. Static SDL2 is used only for the Windows desktop
  build.
- **Cross-compiling, not emulating the compiler.** Building with the x86_64 cross
  compiler is fast. qemu is used only to run the tests.

## The PortMaster package

The port lives in `packaging/portmaster/sidecartridge/`, in the layout the PortMaster
repository expects [2][3]:

```
sidecartridge/
  port.json              metadata; min_glibc 2.17, arch aarch64, genre other
  README.md              shown on the PortMaster site; thanks the creators
  gameinfo.xml           entry for the firmware's game list
  screenshot.png         640x480 picture for the firmware's game list (a desktop capture for now)
  Sidecartridge.sh       launch script (PortMaster's standard template)
  sidecartridge/
    sidecartridge.aarch64        added by the build
    sidecartridge.cfg.example    settings template
    licenses/LICENSE.font8x8.txt one file per bundled component, flat folder
    licenses/LICENSE.font-sans.txt  interface font (baked by tools/fonts/bake_fonts.py)
    licenses/CREDITS.samples.md     the recordings the three sampling engines play (third_party/samples/CREDITS.md)
```

In the install zip, `port.json`, `gameinfo.xml` and the screenshot move into the port
directory, and `README.md` becomes `sidecartridge/sidecartridge.md` [3]. The zip is
installed by PortMaster or dropped, unextracted, into the autoinstall folder (on Knulli,
`/userdata/roms/ports/autoinstall/`) [4]. It is not unpacked into the ports folder by hand.

### Launch script

`Sidecartridge.sh` is PortMaster's native template [5] with these additions:

- `BINARY` and `GAMEDIR="/$directory/ports/sidecartridge"`. The port folder comes from
  the template's variables, not from the script's own location, because on muOS the
  script and the port folder live in different places [3].
- `mkdir -p conf`: user settings and the input log go in `conf/`.
- Three lines print the firmware, CPU and display size, plus `/proc/asound/cards`,
  `/proc/asound/devices` and `/dev/snd`, into the log. These support the USB audio and
  MIDI checks.
- `chmod +x` on the binary, because zip extraction drops the exec bit [2].
- Full speed: before the app starts, every cpufreq policy that offers the `performance` governor is set to
  it, through `$ESUDO`; what each one had goes back when the app ends. `full_speed = 0` in the config file
  turns it off. Minimum and maximum frequency and the firmware's settings file are not touched. The log
  lines start with `speed:`. If the script itself is killed with SIGKILL nothing can restore it, and the next
  start finds `performance` and leaves it; the firmware sets its own governor again when it boots.
- The app runs in the background and the script waits for it, with a `trap` for TERM, INT and HUP: the
  setting goes back at once and the app is told to stop. There is no EXIT trap, because PortMaster's
  `funcs.txt` has one that ours would replace. `tests/test_launch_script.sh` runs the script against
  made-up folders (part of `ctest` on Linux, or `bash tests/test_launch_script.sh`).
- The binary is started with `--fullscreen --no-keyboard`,
  `--size ${DISPLAY_WIDTH}x${DISPLAY_HEIGHT}` and
  `--log-input conf/input-log.csv`.

The rest follows the template exactly:

- finds the control folder, then sources `control.txt` and the firmware's
  `mod_${CFW_NAME}.txt`.
- calls `get_controls`.
- writes `log.txt` with `tee`.
- sets `LD_LIBRARY_PATH` and `SDL_GAMECONTROLLERCONFIG="$sdl_controllerconfig"`.
- starts `$GPTOKEYB2 "$BINARY" &`, calls `pm_platform_helper` and ends with
  `pm_finish`.

PortMaster's guidelines say to use no `trap` [2]; this script departs from that on purpose, for full speed
(see above). It does not use `pkill`, and it does not set `SDL_AUDIODRIVER` or
`SDL_VIDEODRIVER` [2].

What the pieces are:

- **control.txt** (from PortMaster) sets `directory` (`roms` or `roms2`), `controlfolder`,
  `ESUDO` and `GPTOKEYB`/`GPTOKEYB2`, and defines `get_controls`. It also sources
  `device_info.txt` and `funcs.txt` [6].
- **get_controls** picks the controller mapping for the device from PortMaster's
  `gamecontrollerdb.txt`, applies the firmware's button layout, and leaves the result in
  `$sdl_controllerconfig` [6]. The app reads gamepads only through SDL's game controller
  API with that mapping.
- **device_info.txt** exports `DISPLAY_WIDTH`, `DISPLAY_HEIGHT`, `DEVICE_ARCH`,
  `CFW_NAME`, `CFW_VERSION`, `DEVICE_CPU` (the H700 shows as `h700`), `ANALOG_STICKS`,
  `DEVICE_REFRESH_RATE` and more. The display size starts at 640x480 and is then replaced
  from the DRM modes, the framebuffer, or a helper program [6].
- **gptokeyb2** turns pad buttons into key presses for programs that need them. Started
  as `$GPTOKEYB2 "$BINARY" &` with no mapping file, it only provides the exit hotkey [2].
  - PortMaster describes that hotkey as Select+Start on most devices.
  - Knulli's docs give Function+Start as the quit shortcut, and a tester saw Menu+Start
    quit a PortMaster game on Knulli while Select+Start did nothing. Which chord gptokeyb2
    uses depends on the firmware's `HOTKEY` setting.
  - The app does not treat Select+Start as exit (it handles Function+Start itself), so a
    feature placed there is lost on firmwares where gptokeyb2 exits on it. It ignores keyboard input on the
    device (`--no-keyboard`), so keys that gptokeyb2 sends cannot double the pad input.
- **pm_platform_helper** runs per-firmware fixes before launch. **pm_finish** stops
  gptokeyb and resets the terminal [6].
- **libs.aarch64/** in the port folder holds shared libraries the firmware lacks. It is
  added to `LD_LIBRARY_PATH`. Only libraries that `ldd` reports missing may go there
  [2]. sidecartridge needs none, so the folder is absent.
- **Logs:** everything the script and the app print goes to `log.txt` in the port
  folder [5].

### Display size

The launcher's `DISPLAY_WIDTH`x`DISPLAY_HEIGHT` is passed as `--size` and logged, but the
app uses the size SDL reports for the real output. The log shows both on a `display:` line; on
a TV they can differ. From the real size `layout.c` works out, in this order:

1. **Scale.** The picture is doubled for as long as a screen of half the size would still hold
   640x480: twice at 1920x1080 and 2560x1440, four times at 3840x2160. The renderer scales every
   shape as it is drawn, so there is no second copy of the screen.
2. **Edge margin.** `edge_margin` percent stays free on each side, but never so much that less
   than 640x480 is left. Where the margin leaves no room for the scale, the next smaller whole
   number that fits is used.
3. **Widest and tallest.** The picture is at most 16:9 wide and at most square in height, in the
   middle of the screen. Bars in the background colour fill the rest.
4. **Cell.** The largest of 32, 24 or 16 picture pixels that still fits a 40x30 grid.

| Screen | Picture | Scale | Cell | Grid |
|--|--|--|--|--|
| 640x480 | 640x480 | 1 | 16 | 40x30 |
| 720x480 | 720x480 | 1 | 16 | 45x30 |
| 720x576 | 720x576 | 1 | 16 | 45x36 |
| 720x720 | 720x720 | 1 | 16 | 45x45 |
| 1280x720 | 1280x720 | 1 | 24 | 53x30 |
| 1920x1080 | 960x540 | 2 | 16 | 60x33 |
| 2560x1440 | 1280x720 | 2 | 24 | 53x30 |
| 3840x2160 | 960x540 | 4 | 16 | 60x33 |
| 2560x1080 | 960x540 | 2 | 16 | 60x33 |

Leftover pixels become margins. Below 640x480 the app shows a "screen too small" message.

### Before submitting to PortMaster

Still to do, and required [2][3]:

- A real 640x480 screenshot from a device, at most 100 KB. The packaged `screenshot.png` is a
  capture from the desktop build at the same size; replace it before submitting.
- Documented testing on PortMaster's firmware matrix, at 640x480 at least.
- Asking the PortMaster maintainers whether the `trap` and the change of governor in the launch script are
  acceptable: their guidelines say no `trap` and do not mention governors (read 2026-12-26).
- Asking the PortMaster maintainers whether a music tool fits their catalogue.

## Sources

Accessed 2026-12-23.

1. PortMaster, build environments: https://portmaster.games/contribute/porting/build-environments/
2. PortMaster-New repository, contribution and agent guidelines (CONTRIBUTING.md,
   AGENTS.md): https://github.com/PortsMaster/PortMaster-New
3. PortMaster, packaging: https://portmaster.games/contribute/porting/packaging/
4. PortMaster FAQ and installation pages: https://portmaster.games/faq.html and
   https://portmaster.games/installation
5. PortMaster launch script template ("Basic"), linked from the packaging page, and
   merged native ports in PortMaster-New, for example `ports/xye/Xye.sh`.
6. PortMaster-GUI repository: `PortMaster/control.txt`, `device_info.txt`, `funcs.txt`
   and `mod_knulli.txt`, at https://github.com/PortsMaster/PortMaster-GUI/tree/main/PortMaster
7. Knulli docs: PortMaster (https://knulli.org/systems/portmaster/), game storage
   (https://knulli.org/play/add-games/game-storage/) and network transfer
   (https://knulli.org/play/add-games/network-transfer/).

Not verified:

- Whether gptokeyb2 sends any keys when it runs without a mapping file, beyond the exit
  hotkey.
- Which exit chord it uses on each firmware.
- The autoinstall path on the firmware version on hand.

All three are on the device checklist.
