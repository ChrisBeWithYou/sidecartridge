#!/usr/bin/env python3
"""Proves that a change left the styles that were there before exactly as they sound.

    python tools/bandgen/same_sound.py record --render <sc_render before> --out before.json
    python tools/bandgen/same_sound.py check  --render <sc_render after>  --against before.json

`record` renders every style of that build on every engine: loops with the drummer and the style's
sounds, another take, the other tiers and feels, stems, a chop, a session and all one-shots. It
keeps a hash per file, no audio. `check` renders the same list with another build and names every file
that differs, is missing or is new. Styles that only the newer build has are not looked at.

With --fills, `record` makes another list instead, of what the drummer does at the ends of phrases and when he
is asked: every feel on every engine over twelve bars, and three passes of them with a fill asked for
on every 16th of a bar in every length and strength; more takes, tiers and the plain drummer on one
engine each. `check` renders whatever list the file has. "--also=--option" gives an option to every render of
the newer build, and --except STYLE leaves a style out: together they prove that a new switch
changes only what it is meant to.

Standard library only. About 4000 renders: a few minutes on a desktop."""
from __future__ import annotations

import argparse
import concurrent.futures
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ENGINES = ["chip", "fm", "wave", "sid", "quad"]
PRINTS = ["loop", "live", "stems", "chop", "session", "drum-shots", "chord-shots", "lead-notes", "chord-notes",
          "effect-shots"]


def style_ids(render: str) -> dict[str, int]:
    """Every style with how many feels it has."""
    text = subprocess.run([render, "--list"], capture_output=True, check=True).stdout.decode("utf-8")
    out, on = {}, False
    for line in text.splitlines():
        if line == "styles:":
            on = True
        elif on and not line.startswith("  "):
            break
        elif on:
            feels = line[line.index("feels:"):]
            out[line.split()[0]] = len(re.findall(r"(?:feels:|,) \d[+*]* ", feels))
    return out


def jobs(styles: dict[str, int]) -> list[tuple[str, list[str]]]:
    out = []
    for s, feels in styles.items():
        for e in ENGINES:
            base = ["--style", s, "--engine", e, "--sounds", "--drums"]
            out.append((f"{s}/{e}/loops", base + ["--loops", "2"]))
            out.append((f"{s}/{e}/own-voices", ["--style", s, "--engine", e, "--drums", "--loops", "2"]))
            out.append((f"{s}/{e}/take", base + ["--loops", "2", "--take", "3"]))
            out.append((f"{s}/{e}/start", base + ["--style-prog", "start", "--loops", "1"]))
            out += [(f"{s}/{e}/{t}", base + ["--loops", "1", "--tier", t]) for t in ("bare", "sparse", "full")]
            for f in range(feels):
                out.append((f"{s}/{e}/feel{f}", base + ["--loops", "1", "--feel", str(f)]))
                out.append((f"{s}/{e}/next{f}", base + ["--loops", "1", "--feel", str(f), "--drums-next"]))
            out += [(f"{s}/{e}/print-{k}", base + ["--print", k] + (["--takes", "2"] if k == "session" else []))
                    for k in PRINTS]
    return out


def asked(length: str) -> str:
    """Moves for sc_render --live over 36 bars, each on another 16th of its bar."""
    out = []
    for i in range(36 if length == "bar" else 18):
        bar, step = (i, i * 7 % 16) if length == "bar" else (2 * i, i * 5 % 16)
        what = length if length == "bar" or i % 2 else "onebar"
        out.append(f"fill:{what}:{(i + i // 16) % 3}@{bar + 1}.{step // 4 + 1}.{step % 4 + 1}")
    return ",".join(out)


def fill_jobs(styles: dict[str, int], plain: set[str]) -> list[tuple[str, list[str]]]:
    out = []
    for s, feels in styles.items():
        for f in range(feels):
            for n, e in enumerate(ENGINES):
                base = ["--style", s, "--feel", str(f), "--engine", e, "--sounds", "--drums", "--prog", "12_bar_blues"]
                out.append((f"{s}/{f}/{e}/bars", base + ["--loops", "1"]))
                out += [(f"{s}/{f}/{e}/asked-{k}", base + ["--loops", "3", "--live", asked(k)]) for k in ("bar", "beat")]
                if n != f % len(ENGINES):
                    continue
                for more in (["--tier", "bare"], ["--tier", "sparse"], ["--tier", "full"], ["--take", "3"],
                             ["--drums-next"]) + ((["--plain-drums"],) if s in plain else ()):
                    name = more[-1].strip("-")
                    out.append((f"{s}/{f}/{e}/{name}", base + more + ["--loops", "1"]))
                    out.append((f"{s}/{f}/{e}/{name}-asked", base + more + ["--loops", "3", "--live", asked("bar")]))
    return out


def with_plain(render: str) -> set[str]:
    """The styles whose usual feel has a plain drummer."""
    text = subprocess.run([render, "--list"], capture_output=True, check=True).stdout.decode("utf-8")
    return {line.split()[0] for line in text.splitlines() if line.endswith("(plain drummer)")}


def run(render: str, args: list[str]) -> dict[str, str]:
    """Name of every file it makes -> hash."""
    d = tempfile.mkdtemp(prefix="same_")
    try:
        to = ["--out-dir", d] if "--print" in args else ["-o", os.path.join(d, "out.wav")]
        r = subprocess.run([render, *args, *to], capture_output=True, cwd=d)
        if r.returncode:
            return {"": "exit " + str(r.returncode)}
        return {p.relative_to(d).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest()
                for p in sorted(Path(d).rglob("*.wav"))}
    finally:
        shutil.rmtree(d, ignore_errors=True)


def render_all(render: str, todo: list[tuple[str, list[str]]]) -> dict[str, dict[str, str]]:
    with concurrent.futures.ThreadPoolExecutor(max(1, (os.cpu_count() or 2) - 1)) as pool:
        return dict(zip([n for n, _ in todo], pool.map(lambda j: run(render, j[1]), todo)))


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("what", choices=["record", "check"])
    ap.add_argument("--render", required=True)
    ap.add_argument("--out")
    ap.add_argument("--against")
    ap.add_argument("--fills", action="store_true", help="record: the drummer's fills instead of everything")
    ap.add_argument("--also", action="append", default=[], metavar="OPTION")
    ap.add_argument("--except", dest="out_of_it", action="append", default=[], metavar="STYLE")
    a = ap.parse_args()
    render = str(Path(a.render).resolve())
    def failed(files: dict[str, dict[str, str]]) -> list[str]:
        return [n for n, f in files.items() if not f or "" in f]

    if a.what == "record":
        styles = style_ids(render)
        plain = with_plain(render)
        got = render_all(render, fill_jobs(styles, plain) if a.fills else jobs(styles))
        bad = failed(got)
        Path(a.out).write_text(json.dumps({"styles": styles, "files": got, "fills": a.fills, "plain": sorted(plain)}, indent=0), encoding="utf-8")
        print(f"{len(styles)} styles, {len(got)} renders, {sum(map(len, got.values()))} files; {len(bad)} failed")
        return 1 if bad else 0
    old = json.loads(Path(a.against).read_text(encoding="utf-8"))
    styles = {s: n for s, n in old["styles"].items() if s not in a.out_of_it}
    todo = fill_jobs(styles, set(old["plain"])) if old.get("fills") else jobs(styles)
    got = render_all(render, [(n, args + a.also) for n, args in todo])
    before = {n: f for n, f in old["files"].items() if n.split("/")[0] in styles}
    bad = dict.fromkeys(failed(before) + failed(got))  # failing twice in the same way is no match
    for n in list(bad)[:40]:
        print(f"failed: {n}")
    wrong = [n for n, files in before.items() if got.get(n) != files]
    for n in wrong[:40]:
        print(f"differs: {n}")
    print(f"{len(styles)} styles, {len(got)} renders, {sum(map(len, got.values()))} files: "
          + (f"{len(wrong)} DIFFER" if wrong else "all that worked are identical" if bad else "all identical") + (f"; {len(bad)} FAILED" if bad else ""))
    return 1 if wrong or bad or not got else 0


if __name__ == "__main__":
    sys.exit(main())
