#!/usr/bin/env python3
"""Everything that is generated for the styles, in the one order that works. For whoever adds a style:

    python tools/bandgen/regen_styles.py --private <docs/private> --build build/win

 1. the band tables, with the styles of <private>/design/new-styles/data and what single feels change
    (../feels)
 2. the expected counts at the top of tests/test_band_tables.c
 3. the sounds of the styles
 4. a build of sc_prog_read and sc_loudness, which now know the new styles
 5. the loudness of patterns that have none yet, measured and written into the style's own file;
    then the tables again
 6. the progressions of the styles

--check only checks the styles' files. --measure STYLE measures that style's patterns again, after a
change to them. Build and test afterwards as usual. Standard library only."""
from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
COUNTS = ROOT / "tests" / "test_band_tables.c"


def run(*cmd, env=None) -> str:
    r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True, encoding="utf-8", cwd=ROOT,
                       env={**os.environ, **(env or {})})
    if r.returncode:
        raise SystemExit(f"error: {' '.join(map(str, cmd))}\n{(r.stdout + r.stderr)[-3000:]}")
    return r.stdout


def program(build: Path, name: str) -> Path:
    for p in (build / "tools/bandgen/Release" / f"{name}.exe", build / "tools/bandgen" / name):
        if p.exists():
            return p
    raise SystemExit(f"error: no {name} under {build}")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--private", required=True, type=Path)
    ap.add_argument("--build", type=Path, default=ROOT / "build/win")
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--measure", action="append", default=[], metavar="STYLE")
    ap.add_argument("--drop", action="append", default=[], metavar="ID", help="a progression that may go though it is in "
                    "the table: only for a style nobody has songs with yet")
    args = ap.parse_args()
    private, build = args.private.resolve(), args.build.resolve()
    data = private / "design/new-styles/data"
    tables = [sys.executable, ROOT / "tools/bandgen/gen_band_tables.py", "--in",
              private / "virtuoso-port/scrubbed", "--feels", private / "design/drums-stage2", "--styles", data]
    if args.check:
        print(run(*tables, "--check"))
        return 0

    def make_tables() -> None:
        text = COUNTS.read_text(encoding="utf-8")
        for name, n in re.findall(r"^#define (EXPECT_\w+) (\d+)", run(*tables), re.M):
            text, found = re.subn(rf"(?m)^#define {name} \d+", f"#define {name} {n}", text)
            if found != 1:
                raise SystemExit(f"error: {name} is not in {COUNTS.name}")
        COUNTS.write_text(text, encoding="utf-8", newline="\n")

    make_tables()
    print("tables written, counts updated")
    print(run(sys.executable, "-I", private / "design/patch-bank/style_sounds.py",
              env={"SC_ROOT": str(ROOT), "SC_NEW_STYLES": str(data)}).strip())
    run("cmake", "--build", build, "--config", "Release", "--target", "sc_prog_read", "sc_loudness")

    order = [x.strip() for x in (data / "order.txt").read_text(encoding="utf-8").splitlines()]
    changed = False
    paths = [data / f"{x}.json" for x in order if x and not x.startswith("#")]
    for path in paths + sorted((data.parent / "feels").glob("*.json")):
        sid = path.stem
        d = json.loads(path.read_text(encoding="utf-8"))
        if "newFeels" not in d and path.parent != data:
            continue
        have = d.setdefault("loud", {})
        own = {"comp": d.get("newComp", {}), "bass": d.get("newBass", {})}
        if sid not in args.measure and all(set(own[k]) == set(have.get(k, {})) for k in own):
            continue
        new = {"comp": {}, "bass": {}}
        for line in run(program(build, "sc_loudness"), sid).splitlines():
            kind, name, n = line.split()
            if name in own[kind]:
                new[kind][name] = int(n)
        for k in own:
            missing = [n for n in own[k] if n not in new[k]]
            if unknown := [n for n in missing if n not in have.get(k, {})]:
                raise SystemExit(f"error: {sid}: no feel plays {unknown}, so it cannot be measured")
            if missing: # left there for saved songs, which name patterns
                new[k].update({n: have[k][n] for n in missing})
                print(f"{sid}: no feel plays {missing}: their numbers stay")
        # only that one line of the file changes: people write these by hand
        text, found = re.subn(r'(?m)^ "loud": .*,$', lambda _: f' "loud": {json.dumps(new)},',
                              path.read_text(encoding="utf-8"))
        if found != 1:
            raise SystemExit(f'error: {path.name} needs a line of its own:  "loud": {{}},')
        path.write_text(text, encoding="utf-8", newline="\n")
        print(f"{sid}: measured {new}")
        changed = True
    if changed:
        make_tables()
    print(run(sys.executable, ROOT / "tools/bandgen/gen_style_progs.py", "--in",
              private / "design/style-progressions/styles", "--in", private / "design/new-styles/progs",
              "--more", private / "design/new-styles/feels",
              "--reader", program(build, "sc_prog_read"), *(x for i in args.drop for x in ("--drop", i))).strip())
    for f in ("band_tables.c", "band_tables.h", "band_new_styles.h", "sc_style_sounds.h"):
        run(sys.executable, ROOT / "tools/brandcheck/brandcheck.py", ROOT / "core/src" / f)
    print("brand check passed on what was written; now build and run the tests")
    return 0


if __name__ == "__main__":
    sys.exit(main())
