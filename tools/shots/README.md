# Pictures for the documentation

One command takes every picture in `docs/images/` again, from the program built in this tree:

```sh
python tools/shots/shots.py                    # all of them, about three minutes
python tools/shots/shots.py --only band print  # only these scripts
python tools/shots/shots.py --only strip       # hero.png, from the Stage pictures that are there
python tools/shots/shots.py --only hero        # hero.gif
python tools/shots/shots.py --only social      # build/github/social-preview.png, not tracked
```

It needs Python with Pillow, a release build (`docs/build.md`) and a display and an audio device: the program
opens its window and plays, muted. `--app FILE` takes another build.

- Each `.txt` file is a script for the program's `--script` option; its `# args:` line says how to start it.
  A picture `NAME.bmp` becomes `docs/images/NAME.png`, 640x480, lossless.
- Every picture is of the same song, the one START plays. The five Stage scripts take the same moment of it.
- The program runs in `build/shots/run/` with an empty songs folder, so your own songs are not touched. Its
  logs and the frames stay there.
- Scripts run in real time. A picture can be a few milliseconds early or late, so the pictures are alike from one
  run to the next but not identical. Look at them before committing.
- `hero.gif` is four bars with a chip in each, filmed in four runs and joined at the bar lines where the chip
  changes; the reason is beside `HERO` in `shots.py`. A bar whose frames are uneven is filmed again.
