"""Credits for the bundled samples: one text per source that requires or asks for one.

Standard library only; process.py writes with it and verify.py checks with it, so
CREDITS.md and the credit strings in the bank are never written by hand.

Inputs:
  the manifest (which sources ship, their class, what was done to their samples),
  third_party/samples/credits.toml (the creator and the links of each credited source,
    exactly as its owner writes them, and where its title stands in its own text), and
  the source's own texts in licenses/<id>/ (its title and what it asks, taken from
    the file, never typed).

Two texts come out, and they differ on purpose:

  the full credit (CREDITS.md only) says what the attribution licences ask for: the
    title, the creator, where the material is, the licence and a link to it, and what
    was changed;
  the program's string (sc_smp_credits.c) names the creator and the licence and points
    at CREDITS.md. Only a source whose licence REQUIRES credit has one. A credit given
    by courtesy (a public-domain source that asks) is in CREDITS.md alone: its makers'
    names are no legal duty, so they stay out of the program. A string never holds a
    title: a title is its owner's wording and may name a maker or a model, and those
    words belong in the notices and nowhere else.

A title is taken from the source's saved text by reference: the file, the line number
and the SHA-256 of that line. If the saved text ever changes, the hash no longer fits
and the build stops instead of printing something its owner did not write.
"""

from __future__ import annotations

import hashlib
import re

import sgcommon as sg

CREDIT_FLAGS = ("none", "courtesy", "required")
NO_CREDIT = 0xFF
KEYS = ("creator", "source_link")
TITLE_REF = ("title_file", "title_line", "title_sha256")
CREDITS_NAME = "CREDITS.md"     # the file the program's strings point at
GUARD_MIN = 4                   # shortest word of a title that is guarded on its own


def load_credits(path) -> dict:
    if not path.is_file():
        return {}
    data = sg.load_toml(path).get("credit", {})
    for sid, c in data.items():
        for key in KEYS:
            if not c.get(key):
                raise ValueError(f"credits: {sid}: missing {key}")
        ref = [key for key in TITLE_REF if key in c]
        if "title" in c and ref:
            raise ValueError(f"credits: {sid}: a title and a reference to one; give one of them")
        if "title" not in c and len(ref) != len(TITLE_REF):
            raise ValueError(f"credits: {sid}: needs {', '.join(TITLE_REF)} (or a title, if the "
                             f"source's saved texts do not hold it)")
        if "title" in c and not c["title"]:
            raise ValueError(f"credits: {sid}: empty title")
    return data


def title(sid: str, cred: dict, texts: dict[str, bytes]) -> str:
    """The source's title as its owner writes it.

    texts: {file name: bytes} of the source's saved licence texts. With a reference the
    title is the named line of the named file, after the hash of the line is checked,
    less the leading mark in title_strip (a list or heading mark)."""
    if "title" in cred:
        return cred["title"]
    name, number = cred["title_file"], cred["title_line"]
    body = texts.get(name)
    if body is None:
        raise ValueError(f"credits: {sid}: {name} is not among the saved licence texts")
    lines = body.replace(b"\r\n", b"\n").split(b"\n")
    if not isinstance(number, int) or not 1 <= number <= len(lines):
        raise ValueError(f"credits: {sid}: {name} has no line {number}")
    line = lines[number - 1]
    if hashlib.sha256(line).hexdigest() != cred["title_sha256"]:
        raise ValueError(f"credits: {sid}: line {number} of {name} is not the line the title was "
                         f"taken from (the saved text changed; read it again and renew the reference)")
    text = line.decode("utf-8")
    mark = cred.get("title_strip", "")
    if not text.startswith(mark) or not text[len(mark):].strip():
        raise ValueError(f"credits: {sid}: line {number} of {name} does not start with {mark!r} "
                         f"followed by a title")
    return text[len(mark):]


def titles(man: dict, credits: dict, licence_texts: dict[str, dict[str, bytes]]) -> dict[str, str]:
    """Source id -> title, for every credited source."""
    out = {}
    for sid in credited_sources(man):
        if sid not in credits:
            raise ValueError(f"credits: source {sid} carries a credit and has no entry in credits.toml")
        out[sid] = title(sid, credits[sid], licence_texts.get(sid, {}))
    return out


def words(text: str) -> list[str]:
    return re.findall(r"[a-z0-9]+", text.lower())


def own_words(man: dict) -> set[str]:
    """Words of our own names: instrument names and ids, source ids."""
    out: set[str] = set()
    for ins in man["instruments"]:
        out.update(words(ins["name"]))
        out.update(words(ins.get("id", "")))
    for sid in man["sources"]:
        out.update(words(sid))
    return out


def guarded_words(man: dict, the_titles: dict[str, str]) -> dict[str, list[str]]:
    """Source id -> the words of its title that are not words of ours.

    A word counts when it has GUARD_MIN characters or more and a letter in it. What is
    left is what a title brings in from outside: a maker, a model, a product."""
    own = own_words(man)
    out = {}
    for sid, text in the_titles.items():
        seen = []
        for w in words(text):
            if len(w) >= GUARD_MIN and re.search(r"[a-z]", w) and w not in own and w not in seen:
                seen.append(w)
        out[sid] = seen
    return out


def flatten(text: str) -> str:
    """Text as the title check reads it: adjacent C string pieces joined, lower case,
    runs of white space as one space."""
    text = re.sub(r'"[ \t]*\r?\n[ \t]*"', "", text)
    return re.sub(r"\s+", " ", text.lower())


def title_hits(text: str, man: dict, the_titles: dict[str, str]) -> list[str]:
    """What of the credit titles a text of ours holds: whole titles and guarded words.

    Returns descriptions that do not repeat the words themselves, so a report of a
    failure can be pasted anywhere."""
    flat = flatten(text)
    guards = guarded_words(man, the_titles)
    hits = []
    for sid, name in the_titles.items():
        if flatten(name) in flat:
            hits.append(f"the title of {sid}")
        for n, w in enumerate(guards[sid]):
            if re.search(rf"(?<![a-z0-9]){re.escape(w)}(?![a-z0-9])", flat):
                hits.append(f"word {n + 1} of {len(guards[sid])} guarded from the title of {sid}")
    return hits


def credited_sources(man: dict) -> list[str]:
    """Source ids that carry a credit, in the order of the manifest."""
    return [sid for sid, s in man["sources"].items() if s["credit"] != "none"]


def string_sources(man: dict) -> list[str]:
    """Source ids with a string in the program: those whose licence requires credit."""
    return [sid for sid, s in man["sources"].items() if s["credit"] == "required"]


def creator_names(cred: dict) -> list[str]:
    """The names in a creator field, one by one: split at "/", "," and "and" / "or"."""
    parts = re.split(r"/|,|\band\b|\bor\b", cred["creator"])
    return [" ".join(p.split()) for p in parts if p.strip()]


def courtesy_guard(man: dict, credits: dict) -> dict[str, tuple[list[str], list[str]]]:
    """Source id -> (names, words) of the creators of each source credited by courtesy.

    Neither may be in the generated C. The words are those of GUARD_MIN characters or
    more with a letter that are not words of our own names; a shorter given name is
    caught as part of its full name."""
    own = own_words(man)
    out = {}
    for sid in credited_sources(man):
        if man["sources"][sid]["credit"] != "courtesy" or sid not in credits:
            continue
        names = creator_names(credits[sid])
        seen: list[str] = []
        for w in words(credits[sid]["creator"]):
            if len(w) >= GUARD_MIN and re.search(r"[a-z]", w) and w not in own and w not in seen:
                seen.append(w)
        out[sid] = (names, seen)
    return out


def creator_hits(text: str, man: dict, credits: dict) -> list[str]:
    """What a generated C text holds of the creators credited by courtesy.

    Descriptions by number, never the names themselves."""
    flat = flatten(text)
    hits = []
    for sid, (names, guard) in courtesy_guard(man, credits).items():
        for n, name in enumerate(names):
            if re.search(rf"(?<![a-z0-9]){re.escape(flatten(name))}(?![a-z0-9])", flat):
                hits.append(f"name {n + 1} of {len(names)} of the creators of {sid}")
        for n, w in enumerate(guard):
            if re.search(rf"(?<![a-z0-9]){re.escape(w)}(?![a-z0-9])", flat):
                hits.append(f"word {n + 1} of {len(guard)} of the creators of {sid}")
    return hits


def changes(man: dict, sid: str) -> str:
    """What was done to a source's samples, from the manifest rows."""
    rows = [r for r in man["samples"] if r["source_id"] == sid]
    loops = sum(1 for r in rows if r["loop_block"] is not None)
    rates = sorted({int(round(r["rate_hz"] / 1000.0)) for r in rows})
    span = f"{rates[0]}" if len(rates) == 1 else f"{rates[0]} to {rates[-1]}"
    parts = ["reduced to one channel", "trimmed", f"resampled to {span} kHz and tuned"]
    if loops:
        parts.append("looped with a crossfade" + ("" if loops == len(rows) else f" ({loops} of them)"))
    parts.append("levelled")
    parts.append("re-encoded as 4-bit blocks")
    n = len(rows)
    return (f"{n} sample{'s' if n != 1 else ''} taken; " + ", ".join(parts[:-1]) + " and " + parts[-1])


def used_in(man: dict, sid: str) -> list[str]:
    """The instruments with samples of a source, those mixed here from it and others included."""
    return [i["name"] for i in man["instruments"]
            if i["source"] == sid or sid in man["sources"][i["source"]].get("made_of", ())]


def credit_line(man: dict, sid: str, cred: dict, name: str) -> str:
    """The full one-line credit, for CREDITS.md only. name is the source's title."""
    src = man["sources"][sid]
    who = cred["creator"]
    if cred.get("creator_link"):
        who += f" ({cred['creator_link']})"
    text = f"\"{name}\" by {who}"
    if cred.get("via"):
        text += f", {cred['via']}"
    text += f". Source: {cred['source_link']}."
    if cred.get("homepage"):
        text += f" Homepage: {cred['homepage']}."
    if src["credit"] == "required":
        text += f" Licensed under {src['license_name']} ({src['license_url']}), without warranty."
    else:
        text += (f" Dedicated to the public domain under {src['license_name']} "
                 f"({src['license_url']}); credited at the maker's request.")
    text += f" Changes made: {changes(man, sid)}."
    text += f" Used in: {', '.join(used_in(man, sid))}."
    return text


def asked_text(cred: dict, texts: dict[str, bytes]) -> str | None:
    """The source's own words, cut from its saved file between two markers, unmodified."""
    name = cred.get("asked_file")
    if not name:
        return None
    body = texts.get(name)
    if body is None:
        raise ValueError(f"credits: {name} is not among the saved licence texts")
    lines = body.decode("utf-8", errors="replace").replace("\r\n", "\n").split("\n")
    first = next((i for i, ln in enumerate(lines) if cred["asked_from"] in ln), None)
    if first is None:
        raise ValueError(f"credits: {cred['asked_from']!r} is not in {name}")
    last = next((i for i in range(first, len(lines)) if cred["asked_to"] in lines[i]), None)
    if last is None:
        raise ValueError(f"credits: {cred['asked_to']!r} is not in {name}")
    return "\n".join(ln.rstrip() for ln in lines[first: last + 1])


def credit_lines(man: dict, credits: dict, licence_texts: dict[str, dict[str, bytes]]) -> list[str]:
    """The full credits, in the order of credited_sources()."""
    names = titles(man, credits, licence_texts)
    return [credit_line(man, sid, credits[sid], names[sid]) for sid in credited_sources(man)]


def app_line(man: dict, sid: str, cred: dict) -> str:
    """The program's string for one source whose licence requires credit: creator,
    licence, and where the full credit is. One pattern, and no title in it."""
    src = man["sources"][sid]
    return (f"Samples by {cred['creator']}. Licence: {src['license_name']} ({src['license_url']}). "
            f"Full credit: {CREDITS_NAME}, shipped with the app.")


def app_lines(man: dict, credits: dict) -> list[str]:
    """The program's strings, in the order of string_sources(): required credits only."""
    out = []
    for sid in string_sources(man):
        if sid not in credits:
            raise ValueError(f"credits: source {sid} carries a credit and has no entry in credits.toml")
        out.append(app_line(man, sid, credits[sid]))
    return out


def markdown(man: dict, credits: dict, licence_texts: dict[str, dict[str, bytes]]) -> str:
    """CREDITS.md. licence_texts: source id -> {file name: bytes} of the saved texts."""
    ids = credited_sources(man)
    names = titles(man, credits, licence_texts)
    lines = ["# Credits for the bundled samples\n\n",
             "Generated by `tools/samplegen/process.py` from `manifest.json`, `credits.toml` and the\n"
             "saved licence texts. Do not edit by hand.\n\n",
             "The sounds listed here are built from recordings whose makers require credit, or ask\n"
             "for it. Titles, names and links are given as their owners write them. Every other\n"
             "bundled sample comes from a public-domain dedication (CC0 1.0) that asks for nothing;\n"
             "`MANIFEST.md` lists them all.\n\n",
             "This file is the legal notice and ships with the app. For a source whose licence\n"
             "requires credit the program itself carries a short line (creator, licence, and the\n"
             "name of this file); a credit given at a maker's request is here only. The titles\n"
             "stand here and in the sources' own texts under `licenses/`, and nowhere else.\n"]
    for flag, head, lead in (
            ("required", "Credit required",
             "Under an attribution licence, which allows any use, commercial too, and changes, as\n"
             "long as credit is given. Whoever passes these samples on, or a recording made with\n"
             "them, passes the credit line on too.\n"),
            ("courtesy", "Credit given at the maker's request",
             "Public domain: nothing is required. The maker asks for credit and we give it.\n")):
        these = [sid for sid in ids if man["sources"][sid]["credit"] == flag]
        if not these:
            continue
        lines.append(f"\n## {head}\n\n{lead}")
        for sid in these:
            src, cred = man["sources"][sid], credits[sid]
            lines.append(f"\n### {', '.join(used_in(man, sid))}\n\n")
            lines.append(f"- Title: {names[sid]}\n")
            who = cred["creator"] + (f", {cred['creator_link']}" if cred.get("creator_link") else "")
            lines.append(f"- Creator: {who}\n")
            if cred.get("via"):
                lines.append(f"- Also: {cred['via']}\n")
            lines.append(f"- Source: {cred['source_link']} at revision `{src['revision']}`\n")
            if cred.get("homepage"):
                lines.append(f"- Homepage: {cred['homepage']}\n")
            lines.append(f"- Licence: [{src['license_name']}]({src['license_url']}). The text as the source "
                         f"gives it, with its disclaimer of warranties, is in `licenses/{sid}/`.\n")
            lines.append(f"- Changes made: {changes(man, sid)}.\n")
            lines.append(f"- Our source id: `{sid}`\n")
            lines.append(f"\nCredit line:\n\n> {credit_line(man, sid, cred, names[sid])}\n")
            if flag == "required":
                lines.append(f"\nIn the program:\n\n> {app_line(man, sid, cred)}\n")
            else:
                lines.append("\nThis credit is given here only; the program carries no line for it.\n")
            asked = asked_text(cred, licence_texts.get(sid, {}))
            if asked is not None:
                lines.append(f"\nWhat the source says, from `licenses/{sid}/{cred['asked_file']}`, unmodified:\n\n")
                lines.append("```\n" + asked + "\n```\n")
            if cred.get("note"):
                lines.append(f"\n{cred['note']}\n")
    return "".join(lines)


def c_string(text: str, width: int = 88) -> str:
    """A C string literal for ASCII text, split into adjacent pieces."""
    text.encode("ascii")
    out = []
    while text:
        piece, text = text[:width], text[width:]
        out.append('    "' + piece.replace("\\", "\\\\").replace('"', '\\"') + '"')
    return "\n".join(out) if out else '    ""'


def c_source(man: dict, credits: dict) -> str:
    strings = app_lines(man, credits)
    lines = ["/* Generated by tools/samplegen/process.py. Do not edit by hand. */\n",
             "/* Credits for the sampled sounds, one string per source whose licence requires\n"
             " * credit: who made the recordings, under which licence, and the file that holds\n"
             f" * the full credit (third_party/samples/{CREDITS_NAME}, which ships with the app). A\n"
             " * creator's name is written as its owner writes it. No title of a source is in\n"
             " * this file, and no credit given by courtesy: those are in that file only. */\n",
             '#include "sc_smp_bank.h"\n\n',
             "const char *const sc_smp_credits[SC_SMP_CREDIT_COUNT] = {\n"]
    for sid, s in zip(string_sources(man), strings):
        lines.append(f"    /* {sid} */\n{c_string(s)},\n")
    if not strings:
        lines.append('    "",\n')
    lines.append("};\n")
    return "".join(lines)


def parse_c_source(text: str) -> list[str]:
    """The strings back out of c_source()'s output."""
    body = text[text.index("sc_smp_credits[SC_SMP_CREDIT_COUNT] = {"):]
    out, cur, started = [], "", False
    for line in body.split("\n")[1:]:
        s = line.strip()
        if s.startswith('"'):
            piece = s[1: s.rindex('"')]
            cur += piece.replace('\\"', '"').replace("\\\\", "\\")
            started = True
            if s.endswith(","):
                out.append(cur)
                cur, started = "", False
        elif s.startswith("};"):
            break
    if started:
        out.append(cur)
    return out
