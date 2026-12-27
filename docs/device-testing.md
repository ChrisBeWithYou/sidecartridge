# Testing on a handheld

These steps cover installing an early sidecartridge build on an H700-based
handheld running Knulli, running it, and reporting what you find. No programming
knowledge is needed.

What you need:

- The handheld, with Knulli installed and PortMaster installed. To install PortMaster,
  press Start, open Device Settings and choose Install PortMaster.
- The file `sidecartridge.zip`. A developer makes it with `bash packaging/build-port.sh`,
  which writes it to `build/sidecartridge.zip`. CI also produces it.
- Either a microSD card reader for your computer, or the handheld and computer on the
  same Wi-Fi network.
- For the sound checks: headphones, a cable from the handheld's headphone jack to your
  sampler's line input, and optionally a USB sound device and a USB MIDI keyboard.

## 1. Copy the port to the handheld

Do not unzip the file. PortMaster installs it from a folder called `autoinstall`.

**With a card reader**

1. Turn the handheld off and take out the microSD card that holds your games.
2. Put it in the card reader. On a computer it shows up as a drive, often named SHARE.
3. Open `roms`, then `ports`. If there is no `autoinstall` folder inside `ports`,
   create one.
4. Copy `sidecartridge.zip` into `roms/ports/autoinstall/`.
5. Eject the card safely, put it back in the handheld and turn it on.

**Over Wi-Fi**

1. On the handheld, open System Settings, then Services, and turn on SAMBA.
2. On a Windows computer, type `\\KNULLI` into the File Explorer address bar and open
   the `share` folder. If it asks for a login, the user is `root` and the password is in
   the handheld's System Settings, under Security.
3. Open `roms`, then `ports`, and create `autoinstall` there if it is missing.
4. Copy `sidecartridge.zip` into `roms/ports/autoinstall/`.

## 2. Install and find it

1. On the handheld, open the Ports section and start PortMaster. It installs whatever
   it finds in `autoinstall` when it starts.
2. Leave PortMaster. The menu reloads.
3. Open the Ports section again. **sidecartridge** should be in the list.
4. If it is not there, press Start, open Game settings and choose Update gamelists.

The installed files end up in `roms/ports/sidecartridge/`, next to a script called
`Sidecartridge.sh`.

## 3. Run it

Select **sidecartridge** in Ports. The app opens on the start screen, and the
cartridge plays. Press any button: the band goes on and the window opens up to the Stage. Start stops and starts the band from there.

Several checks below read the test readout: audio driver, buffer size and timing, output levels
and button timing. It is hidden in normal use. To see it, put `debug = 1` in
`conf/sidecartridge.cfg` (copy `sidecartridge.cfg.example` there first). The app then opens on
the readout, and a Select tap switches between it and the Stage.

Hold Select for half a second on any screen for a list of every button. The same list is in
the port's `sidecartridge.md`, next to the app.

**To quit,** hold the Menu (Function) button and press Start. Select with Start no longer
quits: it asks the band for a new take. On firmwares where the launcher's input helper
still treats Select with Start as its own exit shortcut, that shortcut closes the app
before the app sees it; note it in your report if that happens.

## 4. Get the log off the handheld

Each launch replaces the log. Copy the files after each test you want to keep.

- `roms/ports/sidecartridge/log.txt` holds everything the app reports: audio driver,
  output devices, buffer size, screen size, controllers, sound and MIDI devices.
- `roms/ports/sidecartridge/conf/input-log.csv` holds every button press and release,
  with a timestamp in microseconds.

Use the card reader or the Wi-Fi share from step 1. Both files are plain text.
Rename them before copying more, for example `log-usb-audio.txt`.

## 5. Sound output and USB audio on Knulli

Knulli sends all sound through its own sound server, PipeWire. The app plays to the
system default output, so whatever output Knulli has selected is what you hear.

- **To use a USB sound device,** plug it into the handheld's USB host port, then open
  Settings, System Settings, Audio Output and select it there. Start sidecartridge
  afterwards. This is the main way to change the output.
- **The app's own device option is a fallback** for when the firmware setting does not
  work. The log lists every output device the app can see (lines starting
  `audio:   0:`, `audio:   1:` and so on). To pick one, copy
  `sidecartridge/sidecartridge.cfg.example` to `conf/sidecartridge.cfg` in the port
  folder and set `audio_device =` to the device's number or part of its name.
- Volume comes from the handheld's own volume buttons. The app shows it for a moment when it
  changes, and says MAXIMUM at 100%. Set `volume_readout = 0` to switch that off.

## 6. Full speed

Most firmwares let the processor slow down when it has little to do. The app makes its sound in short
bursts with pauses between them, so the processor slows down in the pauses and the next burst can take too
long. On an H700-based handheld running Knulli, the built-in benchmark showed blocks of sound that took up
to 142% of the time they have, which can be heard as a crackle. At full speed no block in 32 rows went
over, and the slowest took 56%.

So the launch script switches the processor to full speed when the app starts and puts the firmware's own
setting back when it ends, also after a crash. There is nothing to set in the firmware's menus. It costs some
battery; how much has not been measured. For the longest battery life put `full_speed = 0` in
`conf/sidecartridge.cfg`.

To check it, look for the lines in `log.txt` that start with `speed:`, one at the start and one at the end:

```
speed: policy0 was schedutil, is performance while the app runs (1512 MHz)
speed: policy0 restored to schedutil (1008 MHz)
```

The number is the speed at that moment, so the second one varies. A handheld with two kinds of cores has
two lines each way. Other lines say why nothing was changed: it is switched off in the config file, the
firmware does not offer `performance`, it was at `performance` already, or the change was refused. The app
starts in every case.

Over SSH, once while the app runs and once after quitting:

```sh
grep . /sys/devices/system/cpu/cpufreq/policy*/scaling_governor /sys/devices/system/cpu/cpufreq/policy*/scaling_cur_freq
```

It should say `performance` while the app runs, and afterwards what it said before the app was started.
If the launch script itself is killed the hard way (`kill -9`), nothing is left to put the setting back:
restart the handheld, and the firmware sets its own again.

## 7. Hardware checklist

Fill in one line per item. "Not tested" is a fine answer. Send the filled list with
the `log.txt` and `input-log.csv` files.

Handheld model and firmware version: ____________________

Exit shortcut that worked (Menu + Start, Select + Start, other): ____________________

Checks 3, 4, 5, 9 and 10 need `debug = 1` (section 3).

0. **Start screen.** Without `debug`, start the app. Does the cartridge drop in smoothly, and
   can you read the choices along the bottom? Press a button once it stands still, and in another run while it still falls: does the window open without a
   stutter, and does the band go on without a gap or a new start? The log lines starting `title:` say what
   each cartridge drew and when it was heard, the one starting `gfx: run total TITLE` what the frames cost.
   Leave it alone for a minute: does every cartridge play four bars, and does the next one land on the beat
   its band begins with? Any click, or a note that hangs?
   Then tap R1 in a rhythm: does each tap change the cartridge at once, does its band begin as it sits, and
   does it stay when you stop? Go back to one you heard: is it the same loop? With the D-pad go to START and
   press Start: is it the same style and chip, still playing? (CONTINUE would bring
   your last song's own chip.) Quit, start again, go to another chip and
   choose CONTINUE: does the song's own cartridge going in look intended?
   Choose START again and flip through a few styles on the band page (L1): each brings its own chords,
   key and tempo. Do the new chords come in well at the bar line? They should start
   from their first one there; a chord you write must not move the loop. Change one chord (Select + R1): from
   then on chords, key and tempo stay whatever the style. START once more and change only the tempo (Up on
   the Stage): the same. Does that feel right?
   Result: ____________________

1. **Sound plays.** Press Start: the demo loop plays from the speaker and from
   headphones.
   Result: ____________________

2. **Button to sound feels immediate.** Tap a face button with the loop stopped. Does
   the note start the instant you press? Is it fine for playing chords? Would it be fine
   for fast melodies?
   Result: ____________________

3. **Callback load.** Read the line starting `cb avg` on screen while the loop plays.
   Write down both percentages, then the `cb worst` value, `over` and `late` after a
   minute of playing.
   Result: avg ____ %  max ____ %  worst ____ us  over ____  late ____

4. **Buffer size obtained.** Read the line under `audio`, for example
   `48000Hz buf 256 = 5.33ms`. The same numbers are in the log line starting
   `audio: requested`.
   Result: rate ____ Hz, buffer ____ frames, ____ ms

5. **Headphone output noise and level.** Connect the headphone jack to your sampler's
   line input. Press R1 once so the screen shows `test 1kHz -12dBFS`. Raise the
   handheld's volume step by step and note the highest step where the sampler's meter
   still peaks cleanly, without clipping. Then press R1 again for `test silence` and
   listen or record: is there hiss, hum or whine with the signal silent? Press L1 twice
   to get back to `off`.
   Result: clean volume step ____, noise ____________________

   **Volume readout.** Press the volume buttons on the start screen, the Stage, the Chords screen, the
   band page and the Print page, once and held. Does the number follow without a delay you notice, does it
   agree with the firmware's own display, and is it gone soon after? Go up to the top: does it say MAXIMUM? Open the
   Print page and press Down until TO: the volume stands beside LIVE. Plug a USB sound device in: its volume
   shows once. The log says `route: volume N%, asked in N ms` for every change, and at the end
   how often the sound server was asked and how long that took.
   Result: delay ____, at the top it says ____ %, average ____ ms, worst ____ ms

6. **USB sound device as the output.** Plug a USB sound device into the handheld's USB
   host port, select it in Audio Output (section 5) and start the app. Does it play? Is
   it listed in the log's `audio:` device lines? Did you need `conf/sidecartridge.cfg`?
   Result: ____________________

7. **USB MIDI keyboard.** The port must be the one that takes devices (USB host); if the keyboard
   has another plug, use an adapter for connecting devices, not a charging cable. Start the app, press
   Start so the band plays, then plug the keyboard in.
   - A small keyboard appears at the top left of the Stage. Keys from middle C up play the melody.
   - Hold one key below middle C: from the next beat the band plays that chord, and its name is shown with
     a line under it. The key itself is silent. Hold three or four for a chord of your own. Let go: the
     chord lasts to the end of the bar, then the loop is back where it would have been.
   - Change chords on the beat for a minute, as you would when playing. Does each land on the beat you
     meant? If one comes a beat late, was it played late?
   - Hold a chord with the band stopped: it sounds while you hold it.
   - Does a note start the instant you press? Does soft and hard playing sound different?
   - Hold a high key and pull the plug: the note must end. Plug it in again: it must play again.
   - Hold ten keys at once, then play fast for a minute. Does the sound ever crackle?
   - Quit and look at `log.txt` for the lines that start with `midi:`:

   | Line | What it means |
   |---|---|
   | `the sequencer is open` | the firmware can do it |
   | `/dev/snd/seq: No such file or directory` | this firmware's kernel has no MIDI sequencer |
   | `/dev/snd/seq: Permission denied` | it has one, but not for the user the app runs as |
   | `keyboard 1: NAME` | found; the lines after it show each key. For what was played see the lines that start with `play:`, which are written with `--log-input` |
   | `ignored, it also plays sound: NAME` | it has a sound output too; set `midi_audio_devices = 1` in `conf/sidecartridge.cfg` and start again |
   | `keyboard 1 is gone` | unplugged, or the port gave it too little power |
   | only `the sequencer is open` | the firmware does not see the keyboard: go on below |

   If the keyboard does not show up, log in over SSH with it plugged in and run these:

   ```sh
   id; ls -l /dev/snd            # want: seq, and a midiC1D0 or similar for the keyboard
   cat /proc/asound/cards        # want: the keyboard's name as a card of its own
   cat /proc/asound/seq/clients  # want: a "Client" with its name, marked Kernel
   cat /proc/asound/card*/midi0  # its byte count must grow while keys are pressed and the app runs
   dmesg | tail -30              # what happened when it was plugged in
   ```

   No new card, and nothing in `dmesg`: the port is not in host mode, or the adapter is the wrong kind.
   `over-current`, or a card that comes and goes: too little power, so try a hub with its own power
   supply. A card, but no `seq` and no client: the kernel lacks the sequencer, so report the
   firmware's name and version.

   Then the same through a hub, together with a USB sound device or your sampler: does the sound still
   go to that device, and is the keyboard found? The log should say that the other device is ignored.
   With `midi_audio_devices = 1` its pads should play too.
   Result: port ____________, adapter or hub ____________, longest time "after the key" ____ ms,
   notes ____________________

8. **Input timing log captured.** Press each button a few times, including fast
   repeated taps, quit, and check that `conf/input-log.csv` has one line per press and
   release.
   Result: ____________________

9. **Screen size and cell grid.** Read the second line on screen, for example
   `screen 640x480 cell 16 grid 40x30`. Is the text sharp, with no black bars except
   even margins? Does the log mention a mismatch with the launcher's size?
   Result: ____________________

10. **D-pad release feel.** Hold and release each D-pad direction while watching the
    `held:` line and the event list. Does every release register at once? Do you ever
    see a direction stuck as held, or a diagonal you did not mean?
    Result: ____________________

10a. **Full speed.** Do both `speed:` lines of section 6 stand in `log.txt` after quitting, and does the
    second name the setting the first one started from? Quit once with Menu + Start and once with EXIT on
    the start screen. Put the handheld to sleep and wake it while the app runs: is it still at `performance`?
    Result: ____________________

11. **Exit.** Quit with the shortcut. Does the sound stop cleanly, without a click,
    and does the handheld return to the menu?
    Result: ____________________

12. **Songs come back.** On the start screen choose NEW, put in four chords, go to the Stage
    (Select + R1) and press Start, pick a chip and a style (tap L1), mute a player. Wait until the
    SONG row says SAVED, quit, and start again: is CONTINUE chosen, and is everything as you left
    it, the muted player too? Then choose LOAD: is the song in the list? Does the picture or
    the sound ever stutter when a song saves itself (about two seconds after a change)? The log lines
    starting `songs:` say how long the card took. Then choose START, mute somebody and quit: nothing
    of that may be in the list, and CONTINUE must still have your song. On the CHORDS row press South:
    are your songs in the list, the newest first? (A handheld without a clock may get that order wrong.)
    Result: ____________________

12a. **Flipping through chords.** While the band plays, tap L1, go to the CHORDS row and press Left and
    Right. Does each progression start from its first chord at the next bar line, and do quick presses
    end on the last one asked for? Write a chord of your own (North), come back and flip on: is YOUR OWN
    still there with Left, and with one press of West? On the Stage, does Select + Down show the name of
    the next one until you hear it? Save the song, flip to another stop, wait until the SONG row says SAVED,
    quit and open it again: is YOUR OWN still there? On the STYLE row South makes the band busier and North calmer, as South
    is more on the EFFECTS row: does that feel the right way round?
    Go through the styles there with Left and Right, then with L2 and R2, which go from family to family (the name
    is at the top right): do the neighbours sound related, and is each style in the family you would look in?
    Press West there on BLUES, HOUSE and REGGAE: does each feel (its name is below the style's) sound like its
    name from the next bar, with the same chords? Then flip on the CHORDS row: the feel beside the style's name
    changes with the chords. The tempo moves only when the new feel is not meant for the one that is playing, and
    a line at the bottom says so: on BLUES at 112, West to SLOW 12/8 goes to 62. Does it come in together with the
    feel, and is it a good tempo to start at? After a flip to a slow one, does West bring the old tempo back?
    On the PLAYERS row L2 and R2 do the same with a player's sounds: does one press each way feel the same?
    Result: ____________________

12b. **Back to the start screen.** While the band plays with some SPACE on, tap L1, go to the SONG row
    and choose TITLE (the last one, one step to the left of OPEN). Does the sound stop at once, without
    a click and with no echo left over? Is the cartridge the chip you had, and is CONTINUE chosen? Press
    a button: does your song start from its beginning? Go back and forth a few times. Then choose EXIT:
    does the handheld return to the menu, as with Menu + Start?
    Result: ____________________

12c. **The RAW CHIP switch.** Choose START, tap L1, go to the EFFECTS row and press Left once. While the
    band plays, turn the switch off (North) and on (South): is the difference clear from the next bar
    line, in headphones and over the speaker, and without a click? Which one would you rather sample?
    Does the name say what you hear? On the sampler, the disc chip, the cart chip and the wavetable chip the switch must say NOT HERE.
    One step further left is PUMP: turn it up to MAX while the band plays. Does the band dip with the kick, and
    still do it with the drums muted (hold L1, Left)? Is MAX too much, and does the name say what it does?
    Result: ____________________

12d. **Effect hits and separate files.** While the band plays, tap R1, press Right until WHAT says EFFECT
    HITS, and press West. How long does it say GETTING THE EFFECTS READY? Does the band go and come back
    without a click, and does the sound ever crackle while they are made? You should hear eight sounds, a
    riser and a fall last; turn SPACE up on the band page and try again: do they have the echo and the room?
    Press West in the middle of one: does it stop at once? Then South: how long does it take, and is there a
    new folder in `prints` with eight files? Choose DRUM HITS and print those too (16 files). Load both folders
    into your sampler: can you read the names on its screen, and is the kit in balance without touching the
    levels? Then set AS to ONE FILE and print again: is one file with slices quicker for you or not?
    Result: ready after ____ s, saved after ____ s, ____________________

13. **Pulling the power.** Change something, count to ten, and switch the handheld off the hard way
    (hold the power button). Start it again: the song must be there with the change. Do it once more
    without waiting: the change may be lost, but the song must open as it was before. A song that
    says "cannot be read" is a fault: keep the `songs` folder and send it. Try this with songs you
    can miss.
    Result: ____________________

14. **Long progressions.** On the Chords screen put in more than 16 chords: does the page turn when you
    expect it, and do you always know which half you are in? While it plays, is the beating line on
    the tab of the other page enough to follow the band? Then Select, tap L2, go right to BARS, hold
    South and press Up and Down: does the band change at the next bar line, in time?
    Result: ____________________

15. **On a TV over HDMI.** Connect the TV before switching the handheld on, and start the app after
    that. Restart the app after plugging or unplugging the cable: on some firmwares a running app
    is not told that the screen has changed.
    - Size: does the picture fill the TV, and can you read the bottom line from where you sit? In
      `log.txt` the `display:` lines show the size that was asked for and the real one. Send both.
    - Edges: is anything cut off at the top left (the chord) or on the bottom line? If so, look on
      the TV for a setting that shows the whole picture. If there is none, set `edge_margin = 3` in
      `conf/sidecartridge.cfg`, then 5, and start again. At 720x480 this moves only the sides.
    - Shape: is the chip's round player round, or wide?
    - Sound: where does it come out, at the TV, the headphone jack or a USB device? Is that where
      you expected it? Does it still come out of the handheld after unplugging and a restart?
    - Speed: does the Stage move as smoothly as on the built-in screen? Try the 16-bit FM and the
      wavetable chip too.

    TV size and refresh rate, edges, sound output: ____________________

## What has and has not been tested

- **Tested on one device:** an H700-based handheld running Knulli at 640x480. The package
  installs through PortMaster, the app runs, sound plays through the speakers and through a
  USB audio device, and the Stage runs smoothly on the 8-bit chip's look.
- **Tested off the device:** the desktop build on Windows, and the aarch64 build with every
  test run under emulation.
- **Not tested:** hearing the effect hits on a device, and how long they take to make there; a TV or monitor over HDMI; saved songs on a device, how long its card takes, and switching it off while a song
  is being saved; other firmwares, other screen sizes on a device, and the frame rate of the
  16-bit look on a device.
