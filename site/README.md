# The project page

One page that lets people hear sidecartridge without building it: about a dozen short clips,
the screenshots from `docs/images/`, and where the project stands.

No audio is kept in the repository. Every clip is described by one block in `clips.txt` and
rendered from source by `sc_render` when the site is built, so the clips are the project's
own and anyone can make them again.

| File | What it is |
|---|---|
| `index.html` | The page as written. The build fills in the clips and the commit. |
| `style.css`, `site.js` | Its look and its players. The page works without the script. |
| `clips.txt` | The clips: id, title, caption and the `sc_render` arguments. |
| `../tools/site/build_site.py` | Builds everything into `build/site`. |
| `../.github/workflows/site.yml` | Builds and publishes the site, when started by hand. |

## Build it

You need Python 3.9 or later, CMake with a C compiler, and ffmpeg with libmp3lame on the
PATH. The same command works on Windows and on Linux.

```sh
python tools/site/build_site.py
```

Then open `build/site/index.html`. The page uses relative paths only, so it works from disk.

The script builds `sc_render` in `build/site-tools` (the engine and the renderer, without the
app and SDL2), renders each clip there, and prints a table of every clip's length, loudness
and peak. Other options:

```sh
python tools/site/build_site.py --dry-run            # only print the sc_render lines
python tools/site/build_site.py --listen build/clips # also put each WAV and MP3 there
python tools/site/build_site.py --render PATH        # use an sc_render that is built already
```

## What happens to the audio

The rendered WAV files are left as they are. The copy that becomes an MP3 is turned up by one
fixed gain, so that every clip is about equally loud (the target is -21 LUFS; the MP3 encoder
takes about half a decibel more off, the same for every clip). There is no limiter,
compressor or equaliser. The last 20 ms of every file fade out. The build stops if a clip is
silent or comes too close to full scale. The numbers are at the top of the script, and the
table it prints is also written to `build/site/clips.txt`.

A loop print with `--clean --ring` starts from rest and lets the last notes ring out, so a
clip ends the way the band does and not in the middle of an echo.

A clip with `pads: N` is a chop print. The script cuts it at its N - 1 cut points into
separate files for the pads on the page, and draws each pad's waveform from the same file.

## Add or change a clip

Edit `clips.txt`; the comment at its top explains the format. Then build and listen.

- Keep a clip between 10 and 20 seconds.
- A caption says in one plain sentence what is heard, and nothing the clip does not show.
- Use only what `sc_render` on main can do (`--help` and `--list` say what there is).
- The rule against brand names covers this folder too: titles, captions and file names.

## Rules for the page

- It asks for nothing from another host: no fonts, scripts, styles, pictures or counters.
  The build checks this and stops if it finds one.
- Screenshots are copied from `docs/images/`; add one there and name it in `index.html`.
- It must stay usable with a keyboard alone and without the script.

## Publish it

The workflow `site.yml` builds the site on a Linux runner and publishes it with Pages. It only
runs when someone starts it, so a merge publishes nothing.

1. In the repository's settings, under Pages, set the source to "Actions".
2. Under Actions, choose the workflow "site" and run it on `main`.
3. The deploy job shows the address when it is done.

The comment at the top of the workflow says how to make it run on every change to main.
