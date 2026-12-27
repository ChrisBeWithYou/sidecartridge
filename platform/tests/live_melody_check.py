#!/usr/bin/env python3
"""Checks what live_melody_pages.txt has left behind: python live_melody_check.py DIR

DIR/captures has what went to the sound output, DIR/prints what was saved. Needs no packages.
"""
import pathlib
import sys
import wave

FAILED = []


def check(ok, what):
    print("ok    " if ok else "FAILED", what)
    if not ok:
        FAILED.append(what)


def read(path):
    with wave.open(str(path)) as w:
        assert w.getsampwidth() == 3 and w.getnchannels() == 2, path
        return w.readframes(w.getnframes())


def samples(data):
    return [int.from_bytes(data[i:i + 3], "little", signed=True) for i in range(0, len(data), 3)]


def worst(a, b):
    """The largest difference; without end if one is longer than the other."""
    if len(a) != len(b):
        return float("inf")
    return max((abs(x - y) for x, y in zip(a, b)), default=0)


def print_in(capture):
    """The capture from the downbeat on: behind the first second of silence."""
    run = 0
    for i in range(0, len(capture), 6):
        if any(capture[i:i + 6]):
            if run > 44100:
                return capture[i:]
            run = 0
        else:
            run += 1
    return b""


def main():
    where = pathlib.Path(sys.argv[1])
    captures = sorted((where / "captures").glob("*.wav"), key=lambda p: p.stat().st_mtime)
    saved = {p.name: p for p in (where / "prints").glob("*.wav")}
    lines = sorted(n for n in saved if "_lead" in n)
    check(len(captures) == 3 and len(saved) == 4 and len(lines) == 2,
          f"three captures, two prints and their lines: {sorted(saved)}")
    if FAILED:
        return 1
    whole_name = next(n for n in lines if "4bar" in n)
    cut_name = next(n for n in lines if n != whole_name)
    whole, line = read(saved[whole_name.replace("_lead", "")]), read(saved[whole_name])
    cut, cut_line = read(saved[cut_name.replace("_lead", "")]), read(saved[cut_name])
    heard, alone, stopped = (print_in(read(p)) for p in captures)

    check(len(whole) == len(line) and len(cut) == len(cut_line), "a print and its line are equally long")
    check(len(alone) >= len(whole), "the band alone was heard for as long as that")
    check(heard[:len(whole)] == whole, "the saved print is bit for bit what went to the output")
    check(not any(heard[len(whole):]), "and nothing sounds after its end")
    band, w, li = samples(alone[:len(whole)]), samples(whole), samples(line)
    full = 1 << 23
    check(max(map(abs, w)) < 0.94 * full, f"below the limiter: peak {max(map(abs, w)) / full:.3f}")
    check(max(map(abs, li)) > 0.02 * full, f"the line is there: peak {max(map(abs, li)) / full:.3f}")
    first = next(i for i, x in enumerate(li) if x) // 2
    check(first < 400, f"the note held over the count-down starts on the beat (first sound at frame {first})")
    diff = worst([a - b for a, b in zip(w, li)], band)
    check(diff <= 3, f"print less line is the band alone, to {diff} steps of 24 bits (rounding of three files)")
    check(stopped[:len(cut)] == cut and 0 < len(cut) < len(whole),
          f"the stopped print is what was heard up to its last whole bar ({len(cut) / len(whole) * 4:g} bars)")
    c, cl = samples(cut), samples(cut_line)
    diff = worst([a - b for a, b in zip(c, cl)], band[:len(c)])
    check(diff <= 3 and any(cl), f"and less its line the band alone, to {diff} steps")
    notes = (where / "prints" / "prints.txt").read_text()
    check(all(n in notes for n in saved) and "stopped there" in notes, "each file has its line in prints.txt")
    return 1 if FAILED else 0


if __name__ == "__main__":
    sys.exit(main())
