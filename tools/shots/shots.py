#!/usr/bin/env python3
"""Takes every picture in docs/images again from the program built in this tree. See README.md here."""
import argparse
import collections
import pathlib
import re
import shutil
import subprocess
import sys

from PIL import Image, ImageChops

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent.parent
IMAGES = ROOT / "docs" / "images"
WORK = ROOT / "build" / "shots" / "run"
GITHUB = ROOT / "build" / "github"
SIZE = (640, 480)

# One song for every picture: the one START plays. The keyboard is off because the window has the
# focus and a real key would get into the script; the debug setting is off because scripts switch it
# on and it adds a line to the help page.
SONG = ["--progression", "soul_climb_two_endings"]
COMMON = ["--windowed", "--size", "640x480", "--no-keyboard", "--no-debug"] + SONG

STAGES = ["stage-8bit", "stage-2op", "stage-16bit", "stage-sampler", "stage-disc", "stage-cart", "stage-wave", "stage-6581", "stage-4bit"]
GAP = 8

# The animation: four bars, one chip in each. A chip changes at a bar line and is picked on the band
# page, which would be in the picture just before, so every bar is a run of its own: it starts on
# the chip before, picks the next one in the bar before, and is filmed from the bar line on. Every run
# starts at bar 1 and films its own bar of the second time round, so beats and turns go on
# from one run to the next.
HERO = [  # chip before, steps to the right on the CHIP row
    ("sid", 1),    # to the 8-bit chip
    ("chip", 3),   # past two more to 16-bit FM
    ("fm", 4),     # past the three samplers to the wavetable
    ("wave", 1),   # to the 6581 style, which the first run starts from
]
HERO_TEMPO_STEPS = 4          # presses of Up, 5 BPM each
HERO_BPM = 104 + 5 * HERO_TEMPO_STEPS
HERO_FPS = 12.5
HERO_START = 1000             # ms, the Start press
HERO_DELAY = 55               # ms from the press to the first picture after a bar line
HERO_MAX_GAP = 100            # ms between two frames; a longer one means the computer was busy
HERO_TRIES = 6


def app_path(given):
    names = [given] if given else [
        ROOT / "build/win/platform/Release/sidecartridge.exe",
        ROOT / "build/linux/platform/sidecartridge",
    ]
    for n in names:
        if pathlib.Path(n).is_file():
            return pathlib.Path(n).resolve()
    sys.exit("shots: no program found; build it first or give --app")


def run(app, script, args):
    """Replays one script in WORK. Songs go to an empty folder there, so none of yours are touched."""
    songs = WORK / "songs"
    shutil.rmtree(songs, ignore_errors=True)
    songs.mkdir(parents=True)
    wanted = [line.split("shot ", 1)[1].strip() for line in script.read_text().splitlines()
              if not line.startswith("#") and " shot " in line]
    for name in wanted:
        (WORK / name).unlink(missing_ok=True)
    cmd = [str(app), "--script", str(script), "--songs-dir", "songs"] + COMMON + args
    done = subprocess.run(cmd, cwd=WORK, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                          errors="replace")
    (WORK / (script.stem + ".log")).write_text(done.stdout)
    if "audio: running without sound" in done.stdout and "title" not in args:
        sys.exit(f"shots: {script.name} ran without sound, so the band did not play; see {WORK / (script.stem + '.log')}")
    for name in wanted:
        if not (WORK / name).is_file():
            sys.exit(f"shots: {script.name} did not make {name}; see {WORK / (script.stem + '.log')}")
    return wanted


def load(name):
    im = Image.open(WORK / name).convert("RGB")
    if im.size != SIZE:
        sys.exit(f"shots: {name} is {im.size[0]}x{im.size[1]}, not 640x480 (display scaling?)")
    return im


def save_png(im, path):
    """A palette where the picture has at most 256 colours, else full colour. Lossless either way."""
    colours = im.getcolors(256)
    if colours:
        p = im.quantize(len(colours), method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
        if ImageChops.difference(p.convert("RGB"), im).getbbox() is None:
            im = p
    im.save(path, optimize=True)
    print(f"  {path.relative_to(ROOT).as_posix()}  {path.stat().st_size / 1024:.0f} KB")


def stills(app, only):
    for script in sorted(HERE.glob("*.txt")):
        if only and script.stem not in only:
            continue
        args = []
        for line in script.read_text().splitlines():
            if line.startswith("# args:"):
                args = line.split(":", 1)[1].split()
        for name in run(app, script, args):
            save_png(load(name), IMAGES / (pathlib.Path(name).stem + ".png"))


def strip():
    pics = [Image.open(IMAGES / (n + ".png")).convert("RGB") for n in STAGES]
    w = len(pics) * SIZE[0] + (len(pics) - 1) * GAP
    out = Image.new("RGBA", (w, SIZE[1]), (0, 0, 0, 0))  # the gap shows the page behind it
    for i, p in enumerate(pics):
        out.paste(p, (i * (SIZE[0] + GAP), 0))
    save_png(out, IMAGES / "hero.png")


def bar_palette(pics):
    """One palette for a bar, so that still parts do not flicker. A colour counts by the square root of
    its area: by area alone the dark ground takes the palette and the small players lose their colour."""
    area = collections.Counter()
    for im in pics:
        for n, (r, g, b) in im.getcolors(SIZE[0] * SIZE[1]):
            area[r & 0xFC, g & 0xFC, b & 0xFC] += n
    dots = [c for c, n in area.items() for _ in range(max(1, int(n ** 0.5)))]
    im = Image.new("RGB", (len(dots), 1))
    im.putdata(dots)
    return im.quantize(255, method=Image.Quantize.MEDIANCUT, kmeans=3, dither=Image.Dither.NONE)


def few_colours(pics):
    if all(im.getcolors(256) for im in pics):
        return [im.quantize(256, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE) for im in pics]
    shared = bar_palette(pics)
    return [im.quantize(palette=shared, dither=Image.Dither.NONE) for im in pics]


def hero(app):
    beat = 60000.0 / HERO_BPM
    bars = len(HERO)
    total = bars * 4 * beat
    count = round(total * HERO_FPS / 1000.0)
    at = [total * i / count for i in range(count)]
    pics = []
    for bar, (before, steps) in enumerate(HERO):
        t0 = HERO_START + (bars + bar) * 4 * beat
        lines = [f"{100 + 120 * i} Up" for i in range(HERO_TEMPO_STEPS)] + [f"{HERO_START} Start"]
        lines += [f"{t0 - 3.8 * beat:.0f} L1"]
        lines += [f"{t0 - 3.0 * beat + 150 * i:.0f} Right" for i in range(steps)]
        lines += [f"{t0 - 2.0 * beat:.0f} L1"]
        for i, t in enumerate(at):
            if bar * 4 * beat <= t + 0.01 < (bar + 1) * 4 * beat:
                when = HERO_START + HERO_DELAY + bars * 4 * beat + t
                lines.append(f"{when:.1f} shot hero-{i:03d}.bmp")
        script = WORK / f"hero-{bar + 1}.txt"
        script.write_text("\n".join(lines) + "\n")
        for _ in range(HERO_TRIES):
            names = run(app, script, ["--screen", "stage", "--engine", before])
            times = [(WORK / n).stat().st_mtime * 1000.0 for n in names]
            gaps = [y - x for x, y in zip(times, times[1:])]
            print(f"  bar {bar + 1}: {len(names)} frames, {min(gaps):.0f} to {max(gaps):.0f} ms apart")
            if max(gaps) <= HERO_MAX_GAP:
                break
        else:
            print(f"  bar {bar + 1}: still uneven after {HERO_TRIES} tries; close other programs and retake")
        pics += few_colours([load(n) for n in names])
    # a GIF counts in hundredths of a second: round the times, not the steps, so that nothing adds up
    marks = [round(t / 10.0) for t in at] + [round(total / 10.0)]
    waits = [10 * (b - a) for a, b in zip(marks, marks[1:])]
    path = IMAGES / "hero.gif"
    pics[0].save(path, save_all=True, append_images=pics[1:], duration=waits, loop=0, optimize=False, disposal=1)
    print(f"  {path.relative_to(ROOT).as_posix()}  {path.stat().st_size / 1024:.0f} KB, {count} frames, "
          f"{sum(waits)} ms for {total:.1f} ms of music")


def baked_text(im, face, x, baseline, colour, text):
    """Draws with the application's own glyphs, read out of platform/src/font_data.c. With no picture
    it only measures. Returns where the text ends."""
    src = (ROOT / "platform/src/font_data.c").read_text()
    table = src.split(f"glyphs_{face}[FONT_GLYPHS] = {{", 1)[1].split("};", 1)[0]
    glyphs = [[int(v.strip().rstrip("u")) for v in g.split(",")] for g in re.findall(r"\{([^}]*)\}", table)]
    body = src.split("font_bits[", 1)[1].split("{", 1)[1].split("}", 1)[0]
    bits = [int(v, 0) for v in re.findall(r"0x[0-9a-fA-F]+|\d+", body)]
    for ch in text:
        offset, w, h, gx, gy, adv, present = glyphs[ord(ch) - 32]
        if not present:
            sys.exit(f"shots: the face {face} has no {ch!r}")
        for i in range(w * h if im else 0):
            a = (bits[offset + (i >> 1)] >> (4 * (i & 1)) & 15) * 17
            if a:
                at = (x + gx + i % w, baseline + gy + i // w)
                im.putpixel(at, tuple((o * (255 - a) + c * a) // 255 for o, c in zip(im.getpixel(at), colour)))
        x += adv
    return x


def social():
    """The preview picture for the repository page, 1280x640. Not tracked: it is uploaded by hand."""
    start = Image.open(IMAGES / "start-screen.png").convert("RGB")
    word = start.crop((92, 356, 548, 434))  # the name as the cartridge has it
    out = Image.new("RGB", (1280, 640), word.getpixel((0, 0)))
    for i, name in enumerate(["stage-16bit", "stage-wave"]):
        out.paste(Image.open(IMAGES / (name + ".png")).convert("RGB").crop((0, 0, 640, 444)), (640 * i, 0))
    out.paste(word, ((1280 - word.width) // 2, 458))
    line = "The part of the band your sampler does not have."
    width = baked_text(None, "ui_l", 0, 0, None, line)
    baked_text(out, "ui_l", (1280 - width) // 2, 594, (240, 234, 224), line)
    GITHUB.mkdir(parents=True, exist_ok=True)
    save_png(out, GITHUB / "social-preview.png")


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--app", help="the program (default: the release build in build/)")
    ap.add_argument("--only", nargs="*", help="only these scripts (names without .txt), or strip, social, hero")
    o = ap.parse_args()
    app = app_path(o.app)
    WORK.mkdir(parents=True, exist_ok=True)
    IMAGES.mkdir(parents=True, exist_ok=True)
    stills(app, o.only)
    if not o.only or "strip" in o.only:
        strip()
    if not o.only or "social" in o.only:
        social()
    if not o.only or "hero" in o.only:
        hero(app)


if __name__ == "__main__":
    main()
