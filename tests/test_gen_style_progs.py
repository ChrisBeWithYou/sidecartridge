"""Tries tools/bandgen/gen_style_progs.py on made-up files: what it has to refuse, and that what it
writes says in C what the file said.

    python tests/test_gen_style_progs.py PATH_OF_SC_PROG_READ

It writes to a temporary folder. The committed tables are not touched. Standard library only."""
import contextlib
import importlib.util
import io
import os
import shutil
import re
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve()
STYLE = "rock"
CHORDS = ["1 triad=maj seventh=none length=16 # C", "4 triad=maj seventh=none length=16 # F",
          "5 triad=maj seventh=b7 length=16 # G7", "1 triad=maj seventh=none length=16 # C"]
FIELDS = {"name": "Four plain bars", "key": "C major", "tempo": "120", "bars": "4", "feels": "all",
          "start": "yes", "note": "Home, away and back."}

spec = importlib.util.spec_from_file_location("gen", HERE.parents[1] / "tools" / "bandgen" / "gen_style_progs.py")
gen = importlib.util.module_from_spec(spec)
spec.loader.exec_module(gen)


class OneStyle(gen.Facts):
    """The engine's facts, as if it had a single style."""

    def __init__(self, reader):
        super().__init__(reader)
        self.styles = {STYLE: self.styles[STYLE]}


gen.Facts = OneStyle


@contextlib.contextmanager
def new_folder():
    """With a name of numbers: the brand check reads paths too, and random letters can spell a brand."""
    new_folder.count += 1
    path = Path(tempfile.gettempdir()) / f"progs-{os.getpid()}-{new_folder.count}"
    path.mkdir()
    try:
        yield str(path)
    finally:
        shutil.rmtree(path, ignore_errors=True)


new_folder.count = 0
failures = checks = 0


def check(ok, what):
    global failures, checks
    checks += 1
    if not ok:
        failures += 1
        print(f"FAILED: {what}", file=sys.stderr)


def block(pid=STYLE + "_plain", chords=CHORDS, **changed):
    fields = FIELDS | changed
    return (f"[progression {pid}]\n" + "".join(f"{k} = {v}\n" for k, v in fields.items() if v is not None)
            + "".join(f"chord = {c}\n" for c in chords))


def generate(reader, folder, text, *more):
    """The exit code, what it said, and the C it wrote (empty: none)."""
    root = Path(folder)
    gen.ROOT = root
    gen.OUT_C, gen.OUT_H, gen.OUT_NOTES = root / "t.c", root / "t.h", root / "notes.c"
    (root / "in").mkdir(exist_ok=True)
    (root / "in" / f"{STYLE}.txt").write_text(f"style = {STYLE}\n" + text, encoding="utf-8", newline="\n")
    before = gen.OUT_C.read_bytes() if gen.OUT_C.exists() else None
    sys.argv = ["gen", "--in", str(root / "in"), "--reader", reader, *more]
    said = io.StringIO()
    with contextlib.redirect_stdout(said), contextlib.redirect_stderr(said):
        code = gen.main()
    after = gen.OUT_C.read_bytes() if gen.OUT_C.exists() else None
    if code:
        check(before == after, "a refusal wrote something")
    return code, said.getvalue(), "" if after is None else after.decode() + gen.OUT_NOTES.read_text(encoding="utf-8")


def strings(c):
    """The string literals as C11 reads them: trigraphs first, then escapes."""
    for third, stands_for in zip("=/'()!<>-", "#\\^[]|{}~"):
        c = c.replace("??" + third, stands_for)
    return [re.sub(r"\\(.)", r"\1", s) for s in re.findall(r'"((?:[^"\\\n]|\\.)*)"', c)]


def numbers_are_decimal(c):
    bare = re.sub(r'"(?:[^"\\\n]|\\.)*"|/\*.*?\*/', "", c, flags=re.S)
    return not re.search(r"(?<![\w.])0[0-9]", bare)


def main(reader):
    def refused(what, says, text, *more):
        with new_folder() as folder:
            code, said, _ = generate(reader, folder, text, *more)
        check(code != 0 and says in said, f"{what}: exit {code}, said: {said.strip()[:300]}")

    with new_folder() as folder:
        code, said, c = generate(reader, folder, block())
        check(code == 0, f"the plain one: {said}")
        check(f'"{STYLE}_plain", "Four plain bars"' in c and ", 4, 0, 120, 4, 0, 0, 1, " in c, "its row")
        check(numbers_are_decimal(c), "a number with a zero in front")
        # what has shipped stays
        code, said, _ = generate(reader, folder, block(STYLE + "_other"))
        check(code != 0 and "has shipped and is gone" in said, "an id that is gone")
        check(generate(reader, folder, block(STYLE + "_other"), "--drop", STYLE + "_plain")[0] == 0, "--drop")

    for text in ('Say "yes" \\ no', "What??/", "Why??? ??= ??(", "\\", '"', "a\\n%d%s", "*/ int x; /*"):
        with new_folder() as folder:
            code, said, c = generate(reader, folder, block(name=text, note=text + " indeed"))
            check(code == 0, f"{text}: {said}")
            found = strings(c)
            check(text in found and text + " indeed" in found, f"{text} came out as {found}")

    for field, value in (("bars", "04"), ("bars", "08"), ("bars", "+4"), ("bars", "4.0"), ("bars", "0x4"), ("bars", ""),
                         ("bars", "0"), ("bars", "33"), ("tempo", "0120"), ("tempo", "120.0"), ("tempo", "1_20"),
                         ("tempo", "-120"), ("tempo", "20"), ("feels", "00,01,02,03"), ("feels", "0,1,2,03"),
                         ("feels", "0,1,2,3,"), ("feels", "0, 1"), ("feels", "0,0"), ("feels", "9"),
                         ("key", "H major"), ("key", "C"), ("key", "C happy"), ("start", "1"), ("start", "no"),
                         ("name", "x" * 25), ("name", "a # b"), ("note", "x" * 161), ("note", "a #b")):
        refused(f"{field} = {value}", "error", block(**{field: value}))
    for field in ("bars", "tempo"):
        refused(f"a zero in front of {field}", "without a zero in front", block(**{field: "0" + FIELDS[field]}))
    refused("a missing field", "once and in this order", block(note=None))
    refused("a letter outside ASCII", "not plain ASCII", block(name="Caf\u00e9"))
    refused("digits outside ASCII", "error", block(bars="\u0664"))
    for pid in ("other_plain", STYLE + "_A", STYLE + '_a"', STYLE + "_a\\", STYLE + "_2", STYLE + "_" + "x" * 40):
        refused(f"the id {pid}", "error", block(pid))
    refused("an id twice", "has this id", block() + block())
    refused("bars that do not add up", "add up to", block(bars="3"))
    refused("another symbol", "the comment says", block(chords=["1 triad=maj seventh=none length=16 # Cm"] + CHORDS[1:]))
    refused("no chords", "0 chords", block(chords=[]))
    refused("33 chords", "33 chords", block(chords=CHORDS[:1] * 33))
    refused("a chord of no length", "error", block(chords=["1 triad=maj seventh=none length=0 # C"] + CHORDS[1:]))

    # a form: the marks are in the table, and what is no form of the list or does not fit is refused
    eight = [f"# {'AB'[i // 4]}" if j == 0 and i % 4 == 0 else CHORDS[i % 4] if j else None
             for i in range(8) for j in (0, 1)]

    def formed(lines, form="A4 B4", **more):
        text = block(chords=[], **{"name": "Two parts", "bars": "8", "start": "no", "form": form, **more})
        order = ["name", "key", "tempo", "bars", "form", "feels", "start", "note"]
        head, *rest = text.splitlines()
        rest.sort(key=lambda x: order.index(x.split(" = ")[0]))
        return "\n".join([head, *rest, *(x if x[0] == "#" else "chord = " + x for x in lines if x)]) + "\n"

    plain = block(STYLE + "_first")
    with new_folder() as folder:
        code, said, c = generate(reader, folder, plain + formed(eight))
        marks = re.findall(r"\}, 0, -1, 4, (\d), 16 \}", c)
        check(code == 0 and marks == list("0000" + "1000" + "2000"), f"a form: exit {code}, {said.strip()[:300]}, {marks}")
    twelve = [x for x in eight if x][:5] + ["# A2"] + CHORDS + [x for x in eight if x][5:]
    with new_folder() as folder:
        code, said, c = generate(reader, folder, formed(twelve, "A4 A4 B4", bars="12", start="yes"))
        check(code == 0, f"a style may open with a 12-bar: {said.strip()[:300]}")
    for form in ("A4 C4", "B4 A4", "A2 B6", "A4B4", "A4  B4", "a4 b4", "A04 B4", "A8", "A4 A4", "A4 B4 A4 B4 A4"):
        refused(f"the form '{form}'", "no form a style", plain + formed(eight, form))
    refused("a form that is longer", "does not fit", plain + formed(eight, "A8 B8"))
    refused("a section inside a chord", "does not fit", plain + formed(
        [x.replace("length=16", "length=32") if i == 4 else x for i, x in enumerate(x for x in eight if x) if i != 5]))
    refused("a section without its line", "needs a comment line", plain + formed([x for x in eight if x and x[0] != "#"]))
    refused("a section under another's name", "needs a comment line", plain + formed(
        [x.replace("# B", "# A") for x in eight if x]))
    refused("a style that opens with a form", "a style opens with", formed(eight, start="yes"))
    refused("a form in another place", "once and in this order",
            plain + formed(eight).replace("bars = 8\nform = A4 B4", "form = A4 B4\nbars = 8"))

    # a length is read by the song library; whatever it takes comes out as a plain number
    with new_folder() as folder:
        chords = [x.replace("length=16", "length=016") for x in CHORDS]
        code, _, c = generate(reader, folder, block(chords=chords))
        check(code != 0 or numbers_are_decimal(c), "a length with a zero in front")

    print(f"test_gen_style_progs: {checks} checks, {failures} failures")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main(str(Path(sys.argv[1]).resolve())))
