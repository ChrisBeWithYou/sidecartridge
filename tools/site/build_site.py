#!/usr/bin/env python3
"""Build the project page with its audio clips into one folder.

    python tools/site/build_site.py                 # writes build/site
    python tools/site/build_site.py --dry-run       # only print the sc_render lines

What it does, in order:

  1. builds sc_render (a core-only CMake build in build/site-tools);
  2. reads site/clips.txt and renders every clip with sc_render;
  3. measures each file (EBU R 128 loudness and true peak, with ffmpeg);
  4. turns each clip up by one fixed gain so that they are about equally loud, fades the last
     few milliseconds and encodes an MP3 (see LEVELS below for the exact rule);
  5. cuts a chop print into its regions for the pads on the page;
  6. copies the page, its style sheet, its script and the screenshots it shows;
  7. checks that the page asks for nothing from another host and that every file it names
     is there.

It needs Python 3.9 or later (standard library only), CMake with a C compiler, and ffmpeg
with libmp3lame on the PATH. It runs the same way on Windows and on Linux. Nothing it makes
is kept in the repository: build/ is ignored.

LEVELS. sc_render's files are left as they are; only the copy that becomes an MP3 is changed:

  gain = TARGET_LUFS - (integrated loudness of the rendered file)

held back, if need be, so that the true peak stays under CEILING_DBTP. It is a plain
gain, the same for every sample of the clip: no limiter, no compressor, no equaliser. A clip
with "level: OTHER" in the list takes the gain of that clip instead, so that the two keep
their difference. Then the last FADE_MS milliseconds fade to nothing, so that a file that ends
in the middle of a sound does not click. The MP3 encoder takes about half a decibel more off
at this bit rate, the same for every clip, so the finished files measure a little under the
target. The build stops if a rendered file is silent, or if a finished MP3 comes too close to
full scale or misses the target by more than a decibel.
"""

from __future__ import annotations

import argparse
import html
import math
import os
import re
import shlex
import shutil
import subprocess
import sys
import wave
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
SITE = ROOT / "site"
IMAGES = ROOT / "docs" / "images"

TARGET_LUFS = -21.0    # every clip ends up here; quiet enough that the loudest hit fits
CEILING_DBTP = -1.5    # the true peak of a clip after its gain, before encoding
MP3_CEILING_DBTP = -0.3  # the true peak of a finished MP3; above this the build stops
SILENT_LUFS = -50.0    # a rendered file quieter than this is taken for silence
FADE_MS = 20
MP3_KBITS = 160
MIN_SECONDS, MAX_SECONDS = 10.0, 20.0  # outside this a clip gets a warning, not an error

CHIPS = ("chip", "fm", "wave", "sid", "quad")
PAD_BARS = 15          # columns in the little waveform on each pad
PAD_ROWS = 16          # its height in steps

MARK = "# Built by tools/site/build_site.py"  # first line of clips.txt in the output folder


class Problem(Exception):
    """Something the person running the script has to fix."""


# ---- the clip list -------------------------------------------------------------------------

def read_blocks(path: Path) -> list[list[tuple[str, str, int]]]:
    blocks: list[list[tuple[str, str, int]]] = []
    block: list[tuple[str, str, int]] = []
    for number, raw in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        line = raw.rstrip()
        if line.startswith("#"):
            continue
        if not line.strip():
            if block:
                blocks.append(block)
                block = []
            continue
        if line[0] in " \t":
            if not block:
                raise Problem(f"{path.name}:{number}: a continued line with nothing above it")
            key, value, at = block[-1]
            block[-1] = (key, value + " " + line.strip(), at)
            continue
        key, colon, value = line.partition(":")
        if not colon or not re.fullmatch(r"[a-z]+", key):
            raise Problem(f"{path.name}:{number}: expected 'key: value'")
        block.append((key, value.strip(), number))
    if block:
        blocks.append(block)
    return blocks


def read_clips(path: Path) -> list[dict]:
    """The groups of the list, each with its clips."""
    groups: list[dict] = []
    seen: set[str] = set()      # every id, groups included
    earlier: set[str] = set()   # clips only: what a level may name
    allowed = {
        "group": {"group", "title", "text"},
        "clip": {"clip", "title", "caption", "chip", "args", "level", "pads"},
    }
    needed = {"group": ("title", "text"), "clip": ("title", "caption", "chip", "args")}
    for block in read_blocks(path):
        kind, ident, at = block[0]
        where = f"{path.name}:{at}"
        if kind not in allowed:
            raise Problem(f"{where}: a block starts with 'group:' or 'clip:', not '{kind}:'")
        if not re.fullmatch(r"[a-z0-9]+(-[a-z0-9]+)*", ident):
            raise Problem(f"{where}: '{ident}' is not an id (small letters, digits, hyphens)")
        if ident in seen:
            raise Problem(f"{where}: the id '{ident}' is used twice")
        seen.add(ident)
        item = {"id": ident}
        for key, value, line in block[1:]:
            if key not in allowed[kind] or key in item or key == kind:
                raise Problem(f"{path.name}:{line}: '{key}:' does not belong here")
            item[key] = value
        for key in needed[kind]:
            if not item.get(key):
                raise Problem(f"{where}: '{ident}' has no '{key}:'")
        if kind == "group":
            item["clips"] = []
            groups.append(item)
            continue
        if not groups:
            raise Problem(f"{where}: the clip '{ident}' comes before any group")
        if item["chip"] not in CHIPS:
            raise Problem(f"{where}: chip must be one of {', '.join(CHIPS)}")
        args = shlex.split(item["args"])
        if any(a in ("-o", "--out-dir", "--list", "--help", "-h") for a in args):
            raise Problem(f"{where}: leave -o and --out-dir out of args; the script names the file")
        item["argv"] = args
        item["line"] = "sc_render " + item["args"] + f" -o {ident}.wav"
        if "level" in item and item["level"] not in earlier:
            raise Problem(f"{where}: level names '{item['level']}', which is not an earlier clip")
        if "pads" in item:
            if not item["pads"].isdigit() or not 2 <= int(item["pads"]) <= 64:
                raise Problem(f"{where}: pads must be a number from 2 to 64")
            item["pads"] = int(item["pads"])
        groups[-1]["clips"].append(item)
        earlier.add(ident)
    if not any(g["clips"] for g in groups):
        raise Problem(f"{path.name}: no clips")
    return groups


# ---- tools ---------------------------------------------------------------------------------

def run(cmd: list, cwd: Path | None = None) -> str:
    """Run a program; return what it printed (both streams). Stop with its output if it fails."""
    done = subprocess.run([str(c) for c in cmd], cwd=cwd, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace")
    if done.returncode != 0:
        raise Problem(f"{Path(str(cmd[0])).name} failed ({done.returncode}):\n"
                      f"  {' '.join(str(c) for c in cmd)}\n{done.stdout.strip()}")
    return done.stdout


def build_renderer(build_dir: Path) -> Path:
    """A core-only build: the engine and sc_render, without the application and its SDL2."""
    print(f"building sc_render in {build_dir}")
    run(["cmake", "-S", ROOT, "-B", build_dir, "-DSC_BUILD_APP=OFF", "-DSC_BUILD_TESTS=OFF",
         "-DCMAKE_BUILD_TYPE=Release"])
    run(["cmake", "--build", build_dir, "--config", "Release", "--target", "sc_render",
         "--parallel"])
    for candidate in ("tools/render/sc_render", "tools/render/Release/sc_render.exe",
                      "tools/render/sc_render.exe"):
        if (build_dir / candidate).is_file():
            return build_dir / candidate
    raise Problem(f"sc_render was built but is not where it was expected under {build_dir}")


def measure(ffmpeg: str, path: Path) -> tuple[float, float]:
    """(integrated loudness in LUFS, true peak in dBTP) by EBU R 128."""
    log = run([ffmpeg, "-hide_banner", "-nostats", "-i", path, "-af", "ebur128=peak=true",
               "-f", "null", "-"])
    summary = log[log.rfind("Summary:"):]
    loud = re.search(r"^\s*I:\s*(\S+) LUFS", summary, re.M)
    peak = re.search(r"^\s*Peak:\s*(\S+) dBFS", summary, re.M)
    if not loud or not peak:
        raise Problem(f"could not read ffmpeg's loudness summary for {path.name}")

    def number(text: str) -> float:
        return -math.inf if text.lstrip("-") in ("inf", "nan") else float(text)

    return number(loud.group(1)), number(peak.group(1))


def write(path: Path, text: str) -> None:
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)


def wav_shape(path: Path) -> tuple[int, int]:
    with wave.open(str(path), "rb") as w:
        return w.getnframes(), w.getframerate()


def encode(ffmpeg: str, src: Path, dst: Path, gain_db: float, first: int, frames: int,
           rate: int) -> None:
    """Frames [first, first + frames) of src, with the gain and the closing fade, as an MP3."""
    fade = min(frames, round(FADE_MS * rate / 1000))
    chain = (f"atrim=start_sample={first}:end_sample={first + frames},asetpts=PTS-STARTPTS,"
             f"volume={gain_db:.2f}dB,afade=t=out:ss={frames - fade}:ns={fade}")
    dst.parent.mkdir(parents=True, exist_ok=True)
    run([ffmpeg, "-hide_banner", "-loglevel", "error", "-y", "-i", src, "-af", chain,
         "-map_metadata", "-1", "-fflags", "+bitexact", "-flags:a", "+bitexact",
         "-c:a", "libmp3lame", "-b:a", f"{MP3_KBITS}k", "-ar", "44100", "-ac", "2", dst])


def pad_shapes(path: Path, pads: int) -> list[list[int]]:
    """For each region, PAD_BARS column heights (even, 2..PAD_ROWS) of its waveform."""
    with wave.open(str(path), "rb") as w:
        frames, channels, width = w.getnframes(), w.getnchannels(), w.getsampwidth()
        raw = w.readframes(frames)
    step = channels * width
    columns = pads * PAD_BARS
    peaks = [0] * columns
    for f in range(frames):
        at = f * step
        loudest = 0
        for c in range(channels):
            v = abs(int.from_bytes(raw[at + c * width:at + (c + 1) * width], "little",
                                   signed=width > 1))
            if v > loudest:
                loudest = v
        column = f * columns // frames
        if loudest > peaks[column]:
            peaks[column] = loudest
    top = max(peaks) or 1
    half = PAD_ROWS // 2
    heights = [2 * max(1, min(half, round(half * math.sqrt(p / top)))) for p in peaks]
    return [heights[i * PAD_BARS:(i + 1) * PAD_BARS] for i in range(pads)]


def commit_name() -> str:
    try:
        name = run(["git", "-C", ROOT, "rev-parse", "--short=7", "HEAD"]).strip()
        changed = run(["git", "-C", ROOT, "status", "--porcelain", "--untracked-files=no"]).strip()
    except (Problem, OSError):
        return os.environ.get("GITHUB_SHA", "")[:7] or "unknown"
    return name + (" with changes that are not committed" if changed else "")


# ---- the page ------------------------------------------------------------------------------

def esc(text: str) -> str:
    return html.escape(text, quote=True)


def clock(seconds: float) -> str:
    whole = int(seconds + 0.5)
    return f"{whole // 60}:{whole % 60:02d}"


def pad_html(clip: dict) -> str:
    out = ['        <div class="pads" hidden>',
           f'          <p>The {clip["pads"]} regions, one pad each, cut from this file at its '
           f'{clip["pads"] - 1} cut points.</p>',
           f'          <div class="pad-row" role="group" aria-label="The {clip["pads"]} regions '
           f'of {esc(clip["title"])}">']
    for i, bars in enumerate(clip["shapes"], 1):
        rects = "".join(f'<rect x="{2 * x}" y="{(PAD_ROWS - h) // 2}" width="1" height="{h}"/>'
                        for x, h in enumerate(bars))
        out.append(f'            <button type="button" class="pad" '
                   f'data-src="audio/{clip["id"]}-{i:02d}.mp3" '
                   f'aria-label="Region {i} of {clip["pads"]}">'
                   f'<span aria-hidden="true">{i}</span>'
                   f'<svg viewBox="0 0 {2 * PAD_BARS - 1} {PAD_ROWS}" width="{4 * PAD_BARS - 2}" '
                   f'height="{2 * PAD_ROWS}" preserveAspectRatio="none" aria-hidden="true" '
                   f'focusable="false">{rects}</svg></button>')
    out += ["          </div>", "        </div>"]
    return "\n".join(out)


def line_html(line: str) -> str:
    """The line with each option and its value in a span, so that it wraps between options
    and never inside one. The text is the line itself: single spaces, nothing added."""
    parts: list[list[str]] = []
    for word in line.split(" "):
        if parts and not word.startswith("-"):
            parts[-1].append(word)
        else:
            parts.append([word])
    if len(parts) > 1:  # the program's name stays with its first option
        parts[:2] = [parts[0] + parts[1]]
    return " ".join(f"<span>{esc(' '.join(p))}</span>" for p in parts)


def clips_html(groups: list[dict]) -> str:
    out = []
    for group in groups:
        out += [f'    <section class="group" aria-labelledby="group-{group["id"]}">',
                f'      <h3 id="group-{group["id"]}">{esc(group["title"])}</h3>',
                f'      <p>{esc(group["text"])}</p>']
        for clip in group["clips"]:
            out += [f'      <article class="clip" data-chip="{clip["chip"]}" '
                    f'aria-labelledby="clip-{clip["id"]}">',
                    f'        <h4 id="clip-{clip["id"]}">{esc(clip["title"])}</h4>',
                    f'        <p>{esc(clip["caption"])}</p>',
                    f'        <audio controls preload="metadata" src="audio/{clip["id"]}.mp3" '
                    f'data-title="{esc(clip["title"])}" data-seconds="{clip["seconds"]:.2f}" '
                    f'aria-labelledby="clip-{clip["id"]}">'
                    f'<a href="audio/{clip["id"]}.mp3">{esc(clip["title"])} (MP3, '
                    f'{clock(clip["seconds"])})</a></audio>']
            if "pads" in clip:
                out.append(pad_html(clip))
            out += ['        <div class="made"><span>Made with</span>',
                    f'          <code>{line_html(clip["line"])}</code></div>',
                    "      </article>"]
        out.append("    </section>")
    return "\n".join(out)


def local_files(page: str) -> list[str]:
    """Every src and href of the page that is a file beside it."""
    names = []
    for value in re.findall(r'\b(?:src|href|data-src)="([^"]*)"', page):
        if value.startswith("#") or re.match(r"[a-z][a-z0-9+.-]*:", value, re.I):
            continue
        names.append(value.split("#")[0].split("?")[0])
    return names


def check_page(out: Path) -> None:
    """Nothing is fetched from another host, and every file the page names is there."""
    page = (out / "index.html").read_text(encoding="utf-8")
    for tag, attrs in re.findall(r"<([a-zA-Z0-9]+)\b([^>]*)>", page):
        for value in re.findall(r'\b(?:src|href|srcset|poster|action|data-src)="([^"]*)"', attrs):
            away = re.match(r"(?:[a-z][a-z0-9+.-]*:)?//", value, re.I) is not None
            if away and tag.lower() != "a":
                raise Problem(f"the page loads {value} in a <{tag}>: nothing may come from "
                              f"another host")
    if re.search(r"url\(|@import|<style\b", page, re.I):
        raise Problem("the page has styles of its own; keep them in style.css, where they are checked")
    if re.search(r"<script\b(?![^>]*\bsrc=)", page, re.I):
        raise Problem("the page has a script of its own; keep it in site.js, where it is checked")
    for name in ("style.css", "site.js"):
        text = (out / name).read_text(encoding="utf-8")
        if re.search(r"""https?:|["'(]\s*//|@import""", text, re.I):
            raise Problem(f"{name} names another host or imports something")
    for name in local_files(page):
        if not (out / name).is_file():
            raise Problem(f"the page names {name}, which is not in {out}")


# ---- main ----------------------------------------------------------------------------------

def table(groups: list[dict]) -> str:
    rows = ["file                      seconds  rendered LUFS  rendered dBTP  gain dB  MP3 LUFS  MP3 dBTP"]
    for group in groups:
        for c in group["clips"]:
            rows.append(f"{c['id'] + '.mp3':25s} {c['seconds']:7.2f}  {c['lufs']:13.1f}  {c['peak']:13.1f}"
                        f"  {c['gain']:+7.2f}  {c['mp3_lufs']:8.1f}  {c['mp3_peak']:8.1f}")
    return "\n".join(rows)


def listing(groups: list[dict], commit: str, with_wav: bool) -> str:
    """The clips as text: for the listening folder (with_wav) or beside the page."""
    folder = "" if with_wav else "audio/"
    lines = [MARK, f"# Rendered from commit {commit}.",
             f"# Each MP3 is the rendered file turned up by the gain in the table (target "
             f"{TARGET_LUFS:g} LUFS, no limiter),",
             f"# with the last {FADE_MS} ms faded, at {MP3_KBITS} kbit/s.", ""]
    for group in groups:
        lines += [f"== {group['title']}", ""]
        for c in group["clips"]:
            files = f"{folder}{c['id']}.mp3" + (f", {c['id']}.wav (as rendered)" if with_wav else "")
            lines += [files, f"  {c['title']}", f"  {c['caption']}", f"  {c['line']}"]
            if "pads" in c and not with_wav:
                lines.append(f"  and {folder}{c['id']}-01.mp3 to {c['id']}-{c['pads']:02d}.mp3: "
                             f"its {c['pads']} regions")
            lines.append("")
    lines += [table(groups), ""]
    return "\n".join(lines)


def main() -> int:
    parser = argparse.ArgumentParser(description="Build the project page and its clips.")
    parser.add_argument("--out", type=Path, default=ROOT / "build" / "site",
                        help="where the site goes (default: build/site)")
    parser.add_argument("--build-dir", type=Path, default=ROOT / "build" / "site-tools",
                        help="CMake build folder for sc_render; the rendered WAV files go in "
                             "its clips folder (default: build/site-tools)")
    parser.add_argument("--render", type=Path, help="use this sc_render instead of building one")
    parser.add_argument("--listen", type=Path,
                        help="also put every clip's WAV and MP3 here, with an index.txt")
    parser.add_argument("--dry-run", action="store_true",
                        help="read the list and print the sc_render lines; build nothing")
    opts = parser.parse_args()

    groups = read_clips(SITE / "clips.txt")
    clips = [c for g in groups for c in g["clips"]]
    if opts.dry_run:
        for c in clips:
            print(c["line"])
        return 0

    ffmpeg = shutil.which("ffmpeg")
    if not ffmpeg:
        raise Problem("ffmpeg is not on the PATH; it is needed to measure and encode the clips")
    template = (SITE / "index.html").read_text(encoding="utf-8")
    for slot in ("<!-- CLIPS -->", "<!-- COMMIT -->"):
        if template.count(slot) != 1:
            raise Problem(f"site/index.html must hold {slot} exactly once")

    out = opts.out.resolve()
    if out.exists() and any(out.iterdir()):
        mark = out / "clips.txt"
        if not mark.is_file() or not mark.read_text(encoding="utf-8").startswith(MARK):
            raise Problem(f"{out} is not empty and was not made by this script; "
                          f"empty it yourself or give another --out")
        shutil.rmtree(out)
    (out / "audio").mkdir(parents=True)
    (out / "images").mkdir()
    write(out / "clips.txt", MARK + "\n")  # now, so that a build that stops half way can be run again

    build_dir = opts.build_dir.resolve()
    render = opts.render.resolve() if opts.render else build_renderer(build_dir)
    work = build_dir / "clips"
    work.mkdir(parents=True, exist_ok=True)

    by_id = {}
    for c in clips:
        print(c["line"])
        wav = work / f"{c['id']}.wav"
        wav.unlink(missing_ok=True)  # so that a render that writes nothing is noticed
        run([render] + c["argv"] + ["-o", wav.name], cwd=work)
        if not wav.is_file():
            raise Problem(f"sc_render ran but did not write {wav.name}")
        frames, rate = wav_shape(wav)
        c["seconds"] = frames / rate
        c["lufs"], c["peak"] = measure(ffmpeg, wav)
        if c["lufs"] < SILENT_LUFS:
            raise Problem(f"{wav.name} is silent ({c['lufs']} LUFS)")
        if not MIN_SECONDS <= c["seconds"] <= MAX_SECONDS:
            print(f"  note: {c['seconds']:.1f} s is outside {MIN_SECONDS:g} to {MAX_SECONDS:g} s")
        if "level" in c:
            c["gain"] = by_id[c["level"]]["gain"]
            if c["peak"] + c["gain"] > CEILING_DBTP:
                raise Problem(f"{c['id']} at the gain of {c['level']} would peak at "
                              f"{c['peak'] + c['gain']:.1f} dBTP")
        else:
            c["gain"] = min(TARGET_LUFS - c["lufs"], CEILING_DBTP - c["peak"])
            if c["gain"] < TARGET_LUFS - c["lufs"] - 0.05:
                print(f"  note: held back to {c['gain']:+.2f} dB by its peak; "
                      f"it will be under {TARGET_LUFS:g} LUFS")
        by_id[c["id"]] = c
        mp3 = out / "audio" / f"{c['id']}.mp3"
        encode(ffmpeg, wav, mp3, c["gain"], 0, frames, rate)
        c["mp3_lufs"], c["mp3_peak"] = measure(ffmpeg, mp3)
        if c["mp3_peak"] > MP3_CEILING_DBTP:
            raise Problem(f"{mp3.name} peaks at {c['mp3_peak']} dBTP; lower TARGET_LUFS")
        if "level" not in c and abs(c["mp3_lufs"] - (c["lufs"] + c["gain"])) > 1.0:
            raise Problem(f"{mp3.name} came out at {c['mp3_lufs']} LUFS, not "
                          f"{c['lufs'] + c['gain']:.1f}")
        if "pads" in c:
            if frames % c["pads"]:
                raise Problem(f"{wav.name} has {frames} frames, which is not {c['pads']} equal "
                              f"regions; is it a chop print with --regions {c['pads']}?")
            size = frames // c["pads"]
            for i in range(c["pads"]):
                encode(ffmpeg, wav, out / "audio" / f"{c['id']}-{i + 1:02d}.mp3", c["gain"],
                       i * size, size, rate)
            c["shapes"] = pad_shapes(wav, c["pads"])

    commit = commit_name()
    page = template.replace("<!-- CLIPS -->", clips_html(groups).lstrip())
    page = page.replace("<!-- COMMIT -->", esc(commit))
    write(out / "index.html", page)
    for name in ("style.css", "site.js"):
        shutil.copyfile(SITE / name, out / name)
    for name in sorted(set(local_files(page))):
        if name.startswith("images/"):
            source = IMAGES / name[len("images/"):]
            if not source.is_file():
                raise Problem(f"the page shows {name}, which is not in docs/images")
            shutil.copyfile(source, out / name)
    write(out / "clips.txt", listing(groups, commit, False))
    check_page(out)

    if opts.listen:
        listen = opts.listen.resolve()
        listen.mkdir(parents=True, exist_ok=True)
        for c in clips:
            shutil.copyfile(work / f"{c['id']}.wav", listen / f"{c['id']}.wav")
            shutil.copyfile(out / "audio" / f"{c['id']}.mp3", listen / f"{c['id']}.mp3")
        write(listen / "index.txt", listing(groups, commit, True))
        print(f"clips for listening: {listen}")

    print()
    print(table(groups))
    size = sum(f.stat().st_size for f in out.rglob("*") if f.is_file())
    print(f"\nsite: {out} ({size / 1e6:.1f} MB, from commit {commit})")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Problem as problem:
        print(f"build_site: {problem}", file=sys.stderr)
        sys.exit(1)
