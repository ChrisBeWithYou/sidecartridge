#!/usr/bin/env python3
"""Writes the sound pack: single sounds of the five engines as WAV files, for a sampler without the app.

    python -I tools/pack/gen_pack.py --render build/win/tools/render/Release/sc_render.exe

Everything in it is played by sc_render from pack.song (120 BPM, C major, one bar of Csus2, no effect on), so
the same source gives the same bytes. Per chip: two kits of twelve and the eight hits of hand percussion that go
with each, eight instruments on C, eight effects. A kit keeps its balance and has one gain, and so has its
percussion; notes and effects are each brought to the same peak. Standard library only, no network. See
README.md beside this file.
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile
import wave

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
NAME = "sidecartridge-sounds-1"
RATE = 44100
PEAK = round(0.6 * 8388608)  # -4.4 dBFS, as the prints have it
C2, C4, C5 = 36, 60, 72
KIT_SOUNDS = 12
PERC_SOUNDS = 8
SAMPLED, MACHINE = 68, 65  # sc_voices.h
RECORDED = {"kick", "snare", "tom-low", "tom-mid", "tom-high", "tom-floor"}  # in the sampled kit (sc_pcm.c)

# folder: engine, what it is, second kit, instruments (word, id in sc_voices.h, note)
CHIPS = {
    "6581": ("sid", "6581 style: three oscillators and a filter", SAMPLED,
             [("bass", 120, C2), ("keys", 86, C4), ("bell", 84, C5), ("pluck", 85, C4), ("pad", 87, C4),
              ("stab", 35, C4), ("sync", 80, C4), ("fifth", 121, C4)]),
    "8bit": ("chip", "8-bit chip: pulses, triangle and noise", SAMPLED,
             [("bass", 106, C2), ("keys", 16, C4), ("bell", 26, C5), ("pluck", 105, C4), ("pad", 37, C4),
              ("stab", 35, C4), ("echo", 109, C4), ("buzz", 107, C4)]),
    "4bit": ("quad", "four channels with 4-bit waves", SAMPLED,
             [("bass", 124, C2), ("keys", 21, C4), ("bell", 26, C5), ("pluck", 126, C4), ("choir", 38, C4),
              ("stab", 35, C4), ("morph", 125, C4), ("static", 127, C4)]),
    "fm": ("fm", "16-bit FM: four operators", SAMPLED,
           [("bass", 96, C2), ("keys", 98, C4), ("bell", 100, C5), ("pluck", 103, C4), ("strings", 57, C4),
            ("brass", 99, C4), ("scream", 101, C4), ("organ", 102, C4)]),
    "wave": ("wave", "wavetables with a filter", MACHINE,
             [("bass", 114, C2), ("keys", 118, C4), ("bell", 115, C5), ("pluck", 116, C4), ("pad", 112, C4),
              ("stack", 119, C4), ("talk", 113, C4), ("sub", 49, C2)]),
}
NOTE = {C2: "C2", C4: "C4", C5: "C5"}

README = """SIDECARTRIDGE SOUNDS 1

280 single sounds from the five sound engines of sidecartridge, an open-source
music instrument for handhelds. They are for the pads of your sampler.

  6581   6581 style: three oscillators and a filter
  8bit   8-bit chip: pulses, triangle and noise
  4bit   four channels with 4-bit waves
  fm     16-bit FM: four operators
  wave   wavetables with a filter

In each folder:

  kit-1, kit-2   12 drums each. The drums of a kit keep their balance, so the
                 kit sits together as it is.
  percussion-1, percussion-2
                 The hand percussion that goes with each kit, 8 hits: clap,
                 shaker, tambourine, cowbell, clave, two congas and a conga
                 slap. They keep their balance among themselves, so shaker and
                 tambourine are quieter than the clap. Against the drums of
                 the kit, set the level by ear.
  notes          8 instruments, one note each, held for one second. The note is
                 at the end of the name; C4 is middle C.
  fx             8 effects. Riser and fall last one bar at 120 BPM.

All files are WAV, 44.1 kHz, 24 bits, two identical channels, with no echo, room
or other effect on them. No folder has more than 16 files. LIST.txt names every
file with its length and how it was made.

They are in the public domain. Use them for anything, no credit needed. See
LICENSE.txt.
"""

LICENSE_HEAD = """The sounds in this pack were made by the sidecartridge project with its own sound
engines. The project dedicates them to the public domain under CC0 1.0 Universal:
you can copy, change and use them, also commercially, without asking and without
giving credit.

The kicks, snares and toms in the kit-2 folders of 6581, 8bit, 4bit and fm also
contain recordings of a drum kit. Those who recorded it dedicated the recordings
to the public domain under CC0 1.0 as well; no credit is asked for. They are listed
in recordings/RECORDINGS.txt. Nothing else in the pack contains a recording.

The full text of CC0 1.0 Universal follows.

------------------------------------------------------------------------------

"""

RECORDINGS_HEAD = """Recordings used in the kicks, snares and toms of the kit-2 folders of 6581, 8bit,
4bit and fm. They were layered with drums from our own engines, driven, shortened
and brought down to the few bits these chips had. All are CC0 1.0 (LICENSE.txt).

name             source    SHA-256 of the original file
"""


def read_wav(path):
    with wave.open(path, "rb") as w:
        assert (w.getframerate(), w.getsampwidth(), w.getnchannels()) == (RATE, 3, 2), path
        raw = w.readframes(w.getnframes())
    left = [int.from_bytes(raw[i:i + 3], "little", signed=True) for i in range(0, len(raw), 6)]
    right = [int.from_bytes(raw[i:i + 3], "little", signed=True) for i in range(3, len(raw), 6)]
    if left != right:
        raise SystemExit(f"{path}: the channels differ, so something is not mono")
    return left


def write_wav(path, x):
    raw = bytearray()
    for v in x:
        raw += v.to_bytes(3, "little", signed=True) * 2
    with wave.open(path, "wb") as w:
        w.setnchannels(2)
        w.setsampwidth(3)
        w.setframerate(RATE)
        w.writeframes(bytes(raw))


def peak(x):
    return max(map(abs, x))


def scaled(x, gain):
    return [round(v * gain) for v in x]


def render(tool, args):
    """The files of one print: [(word, samples)] in their order. The word is what stands between number and tempo."""
    with tempfile.TemporaryDirectory(prefix="sc-pack-") as tmp:
        cmd = [tool, "--song", os.path.join(HERE, "pack.song"), *args, "--separate", "--out-dir", tmp]
        done = subprocess.run(cmd, capture_output=True, text=True)
        if done.returncode:
            raise SystemExit(f"{' '.join(cmd)}\n{done.stderr}")
        folder, = [d for d in os.listdir(tmp) if os.path.isdir(os.path.join(tmp, d))]
        out = []
        for f in sorted(os.listdir(os.path.join(tmp, folder))):
            out.append((f[3:].split("_")[0], read_wav(os.path.join(tmp, folder, f))))
        return out


def recordings():
    rows = []
    with open(os.path.join(ROOT, "third_party", "samples", "MANIFEST.md"), encoding="utf-8") as f:
        for line in f:
            c = [x.strip().strip("`") for x in line.split("|")]
            if len(c) > 9 and len(c[9]) == 64 and c[1] in ("dry_kit_kick", "dry_kit_snare", "dry_kit_tom_low"):
                rows.append(f"{c[1]:<16} {c[8]:<9} {c[9]}\n")
    assert len(rows) == 3
    return "".join(rows)


def make(tool, top):
    listing = []

    def put(chip, folder, name, x, sound, note, how):
        os.makedirs(os.path.join(top, chip, folder), exist_ok=True)
        write_wav(os.path.join(top, chip, folder, name + ".wav"), x)
        listing.append((f"{chip}/{folder}/{name}.wav", sound, note, f"{len(x) / RATE:.2f} s", how))

    for chip, (engine, _, second, instruments) in CHIPS.items():
        for k, kit in ((1, None), (2, second)):
            voice = ["--voice", f"drums={kit}"] if kit else []
            hits = render(tool, ["--engine", engine, *voice, "--print", "drum-shots"])[:KIT_SOUNDS]
            gain = PEAK / max(peak(x) for _, x in hits)
            for word, x in hits:
                recorded = kit == SAMPLED and word in RECORDED
                put(chip, f"kit-{k}", f"{word}-{chip}-{k}", scaled(x, gain), word, "-",
                    "engine and a recording" if recorded else "engine")
            hits = render(tool, ["--engine", engine, *voice, "--print", "perc-shots"])
            gain = PEAK / max(peak(x) for _, x in hits)
            for word, x in hits:  # the engine's own on every kit: the sampled one has no recording of these
                put(chip, f"percussion-{k}", f"{word}-{chip}-{k}", scaled(x, gain), word, "-", "engine")
        for word, voice, note in instruments:
            (_, x), = render(tool, ["--engine", engine, "--voice", f"lead={voice}", "--print", "lead-notes",
                                    "--note", str(note)])
            put(chip, "notes", f"{word}-{chip}-{NOTE[note]}", scaled(x, PEAK / peak(x)), word, NOTE[note], "engine")
        for word, x in render(tool, ["--engine", engine, "--print", "effect-shots"]):
            end = "-120" if word in ("riser", "fall") else "-Csus2" if word == "sparkle" else ""
            put(chip, "fx", f"{word}-{chip}{end}", scaled(x, PEAK / peak(x)), word,
                "Csus2" if end == "-Csus2" else "-", "engine")

    with open(os.path.join(top, "README.txt"), "w", encoding="ascii", newline="\r\n") as f:
        f.write(README)
    with open(os.path.join(ROOT, "third_party", "samples", "licenses", "jazz-kit", "LICENSE"), encoding="utf-8") as f:
        cc0 = f.read()
    assert "CC0 1.0 Universal" in cc0
    with open(os.path.join(top, "LICENSE.txt"), "w", encoding="utf-8", newline="\r\n") as f:
        f.write(LICENSE_HEAD + cc0)
    os.makedirs(os.path.join(top, "recordings"))
    with open(os.path.join(top, "recordings", "RECORDINGS.txt"), "w", encoding="ascii", newline="\r\n") as f:
        f.write(RECORDINGS_HEAD + recordings())
    with open(os.path.join(top, "LIST.txt"), "w", encoding="ascii", newline="\r\n") as f:
        f.write(f"{'file':<40} {'sound':<11} {'note':<6} {'length':<8} made of\n")
        for row in listing:
            f.write(f"{row[0]:<40} {row[1]:<11} {row[2]:<6} {row[3]:<8} {row[4]}\n")


def check(top):
    """What the README promises, read back from the files. Returns how many sounds and bytes there are."""
    sounds = size = 0
    seen, heard = set(), {}
    for folder, _, files in os.walk(top):
        waves = [f for f in files if f.endswith(".wav")]
        assert len(waves) <= 16, folder
        size += sum(os.path.getsize(os.path.join(folder, f)) for f in files)
        loudest = 0
        for f in waves:
            assert f.isascii() and len(f) <= 31 and f not in seen, f
            seen.add(f)
            x = read_wav(os.path.join(folder, f))
            same = heard.setdefault(tuple(x), f)
            assert same == f, f"{f} is {same} again"
            loud = peak(x)
            loudest = max(loudest, loud)
            assert x[-1] == 0 and abs(x[0]) < 0.2 * 8388608 and len(x) >= RATE // 50, f
            assert "kit-" in folder or "percussion-" in folder or abs(loud - PEAK) <= 1, f
            assert loud > PEAK // 40, f
            if "percussion-" in folder:  # heard at once, and rung out: the last 10 ms are 60 dB down
                assert peak(x[:RATE // 200]) > loud // 50 and peak(x[-RATE // 100:]) * 1000 <= loud, f
        assert not waves or abs(loudest - PEAK) <= 1, folder
        sounds += len(waves)
    for chip in CHIPS:
        have = {d: len(os.listdir(os.path.join(top, chip, d))) for d in os.listdir(os.path.join(top, chip))}
        assert have == {"kit-1": KIT_SOUNDS, "kit-2": KIT_SOUNDS, "percussion-1": PERC_SOUNDS,
                        "percussion-2": PERC_SOUNDS, "notes": 8, "fx": 8}, (chip, have)
    return sounds, size


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("--render", required=True, help="the sc_render program")
    a.add_argument("--out", default=os.path.join(ROOT, "build", "pack"), help="folder to put it in (default: build/pack)")
    a.add_argument("--replace", action="store_true", help=f"remove an older {NAME} in there first")
    o = a.parse_args()
    top = os.path.join(o.out, NAME)
    if os.path.exists(top):
        if not o.replace:
            raise SystemExit(f"{top} is there already; --replace makes it anew")
        shutil.rmtree(top)
    os.makedirs(top)
    make(os.path.abspath(o.render), top)
    sounds, size = check(top)
    print(f"{top}: {sounds} sounds, {size / 1e6:.1f} MB with the texts")
    return 0


if __name__ == "__main__":
    sys.exit(main())
