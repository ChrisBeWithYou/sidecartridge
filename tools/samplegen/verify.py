#!/usr/bin/env python3
"""Check the shipped sample data against its manifest and its notices.

Needs only the Python standard library, and no network. It reads the committed C
sources back, so it checks the bytes a build would compile:

  1. every data array has exactly one manifest row and one zone table entry, and
     the other way round; the table's numbers are the manifest's;
  2. every row has every provenance field and names a source in the source list whose
     class the rule accepts (public domain, or attribution alone); its sentence is
     found in that source's saved licence text, and no saved text carries a condition
     the rule refuses;
  3. the saved licence texts are the fetched ones (size and SHA-256);
  3a. credits: every instrument from an attribution source carries a credit line, every
     credit line's source has its licence text saved, and CREDITS.md and the credit
     strings in the bank are exactly what the generator writes. The program has a
     string only for a source whose licence requires credit: an instrument credited by
     courtesy points at none, and no name of a courtesy source's creators is in the
     generated C;
  3b. titles: a source's title is its owner's wording and may name a maker or a model,
     so it stands only in CREDITS.md and in the source's own texts under licenses/.
     It is taken from the saved text by file, line number and line hash (a changed
     text fails here). Neither a title nor any word of one that is not a word of our
     own names may be in the generated C under core/src/samples, nor in any other
     file of tools/samplegen or third_party/samples;
  4. the SHA-256 of every array is the manifest's, and the sizes add up;
  5. every zone decodes: flags, shifts, a loop that decodes the same on every pass
     (three passes are compared), no clipping, and a seam no rougher than allowed;
  6. the error figures recorded when the data was made are inside the bounds below;
  7. the interpolation table is the one the formula gives, and the expected decoder
     results in sc_smp_check.h (which a C test compares a decoder with) are right.

With the cache of originals (--cache, or the default place if it exists):

  8. the SHA-256 of every original used is the manifest's, and each source's
     fetch log says the licence gate passed.

With --rebuild (needs numpy, and soundfile for FLAC): run process.py --check, which
makes everything again from the originals and compares it with what is committed.

With --ccheck FILE: compare the output of the C check program (tools/samplegen/ccheck)
with this decoder, sample for sample by hash.

Exit status 0 when everything holds.
"""

from __future__ import annotations

import argparse
import re
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import sgbank  # noqa: E402
import sgcodec as codec  # noqa: E402
import sgcommon as sg  # noqa: E402
import sgcredits  # noqa: E402

# Bounds. A zone outside them fails; process.py warns earlier, at tighter values.
MIN_SNR_DB = 15.0            # whole zone, decoded against what was encoded
MIN_LOOP_SNR_DB = 20.0       # the loop alone
MAX_TICK_DB = -15.0          # error of the loop's first block against the loop's level
MAX_SEAM = 4.0               # step across the wrap, in units of the loop's usual step
MAX_PEAK = 32000             # decoded peak; 32767 would mean clipping
MIN_LOOP_MATCH = 0.6         # likeness of the two ends before the crossfade
MIN_ENSEMBLE_MATCH = 0.3     # the same for a section of players (crossfade "matched")
MAX_BYTES = 4000000          # the whole bank
MIN_RATE, MAX_RATE = 15500, 32500   # 16 to 32 kHz, give or take the tuning to the loop

ROW_FIELDS = (
    "id", "shipped", "instrument", "instrument_name", "kind", "key_lo", "key_hi", "root_key",
    "rate_hz", "rate_q16", "samples", "blocks", "bytes", "source_id", "source_revision",
    "source_class", "credit", "sha256_original", "original_size", "license",
    "license_name", "license_url", "license_quote", "license_quote_from", "license_text",
    "date_downloaded", "sha256_shipped", "processing", "quality",
)
# Fields that would put a source's name or address into the manifest.
NAMING_FIELDS = ("source_name", "source_url", "original_file", "original_url", "author",
                 "name", "origin", "url", "base_url")
ID_RE = re.compile(r"^[a-z][a-z0-9_]*$")


class Report:
    def __init__(self) -> None:
        self.errors: list[str] = []
        self.done: list[str] = []

    def fail(self, text: str) -> None:
        self.errors.append(text)
        print(f"FAIL  {text}")

    def ok(self, text: str) -> None:
        self.done.append(text)
        print(f"ok    {text}")

    def note(self, text: str) -> None:
        print(f"note  {text}")


def flat(data: bytes) -> str:
    return sg.squash(data.decode("utf-8", "replace"))


def check_tables(bank: dict, man: dict, rep: Report) -> dict:
    """Arrays, zone table, enums and manifest rows all name the same zones."""
    rows = {}
    for r in man["samples"]:
        if r.get("id") in rows:
            rep.fail(f"manifest: {r.get('id')} appears twice")
        rows[r.get("id")] = r
    ids = [z["id"] for z in bank["zones"]]
    before = len(rep.errors)
    if sorted(ids) != sorted(bank["arrays"]):
        rep.fail("the zone table and the data arrays do not name the same zones")
    if sorted(ids) != sorted(rows):
        missing = sorted(set(ids) - set(rows))
        extra = sorted(set(rows) - set(ids))
        rep.fail(f"manifest rows and shipped zones differ: no row for {missing}, no data for {extra}")
    if ids != bank["enum_zones"]:
        rep.fail("the zone enum is not in the order of the zone table")
    if ids != [r["id"] for r in man["samples"]]:
        rep.fail("manifest rows are not in the order of the zone table")
    for z in bank["zones"]:
        r = rows.get(z["id"])
        data = bank["arrays"].get(z["id"])
        if r is None or data is None:
            continue
        if not ID_RE.match(z["id"]):
            rep.fail(f"{z['id']}: not a plain lower-case id")
        pairs = (("blocks", z["blocks"]), ("loop_block", z["loop_block"]),
                 ("rate_q16", z["rate_q16"]), ("root_key", z["root_key"]),
                 ("key_lo", z["key_lo"]), ("key_hi", z["key_hi"]),
                 ("bytes", len(data)), ("samples", z["blocks"] * codec.BLOCK_SAMPLES))
        for name, have in pairs:
            if r.get(name) != have:
                rep.fail(f"{z['id']}: {name} is {have} in the data and {r.get(name)} in the manifest")
        if len(data) != z["blocks"] * codec.BLOCK_BYTES:
            rep.fail(f"{z['id']}: {len(data)} bytes is not {z['blocks']} blocks")
        if abs(r.get("rate_hz", 0) - z["rate_q16"] / 65536.0) > 0.01:
            rep.fail(f"{z['id']}: rate_hz and rate_q16 disagree")
        for name in ("decay_cb_s", "level_cb"):
            if r.get(name) != z[name]:
                rep.fail(f"{z['id']}: {name} differs from the manifest")
        if not MIN_RATE <= z["rate_q16"] / 65536.0 <= MAX_RATE:
            rep.fail(f"{z['id']}: rate {z['rate_q16'] / 65536.0:.0f} Hz is outside "
                     f"{MIN_RATE} to {MAX_RATE} Hz")
    # instruments: contiguous, in rising key order, each key served once
    names = [i["id"] for i in man["instruments"]]
    if names != bank["enum_instruments"] or len(names) != len(bank["instruments"]):
        rep.fail("the instrument enum, table and manifest differ")
    at = 0
    for mi, bi in zip(man["instruments"], bank["instruments"]):
        zs = bank["zones"][bi["first_zone"]: bi["first_zone"] + bi["zone_count"]]
        if bi["first_zone"] != at or [z["id"] for z in zs] != mi["zones"]:
            rep.fail(f"{mi['id']}: zones in the table are not the manifest's")
        at += bi["zone_count"]
        if bi["name"] != mi["name"] or bi["kind"] != mi["kind"]:
            rep.fail(f"{mi['id']}: name or kind differs from the manifest")
        if bi["credit"] != mi["credit"] or bi["credit_index"] != mi["credit_index"]:
            rep.fail(f"{mi['id']}: credit flag or index differs from the manifest")
        if not ID_RE.match(mi["id"]):
            rep.fail(f"{mi['id']}: not a plain lower-case id")
        if any(not z["id"].startswith(mi["id"] + "_") for z in zs):
            rep.fail(f"{mi['id']}: a zone id does not start with the instrument id")
        if bi["kind"] == "kit":
            if [z["key_lo"] for z in zs] != list(range(len(zs))) or any(z["key_lo"] != z["key_hi"] for z in zs):
                rep.fail(f"{mi['id']}: kit slots are not 0..{len(zs) - 1}")
        else:
            for a, b in zip(zs, zs[1:]):
                if b["key_lo"] != a["key_hi"] + 1:
                    rep.fail(f"{mi['id']}: key ranges of {a['id']} and {b['id']} do not meet")
            for z in zs:
                if not z["key_lo"] <= z["root_key"] <= z["key_hi"]:
                    rep.fail(f"{z['id']}: root key outside its range")
        if mi["bytes"] != sum(len(bank["arrays"][z["id"]]) for z in zs):
            rep.fail(f"{mi['id']}: bytes differ from the manifest")
    if at != len(bank["zones"]):
        rep.fail("zones left outside every instrument")
    total = sum(len(d) for d in bank["arrays"].values())
    if total != man["total_bytes"] or str(total) + "u" != bank["defines"].get("SC_SMP_DATA_BYTES"):
        rep.fail(f"total size {total} differs from the manifest or the header")
    if total > MAX_BYTES:
        rep.fail(f"total size {total} is over {MAX_BYTES}")
    if len(rep.errors) == before:
        rep.ok(f"{len(ids)} zones in {len(names)} instruments, {total} bytes: data, tables and manifest agree")
    return rows


def check_provenance(rows: dict, man: dict, root: Path, rep: Report) -> dict:
    before = len(rep.errors)
    try:
        sources_file = sg.load_sources(root / sg.SOURCES_FILE)
    except ValueError as e:
        rep.fail(f"source list: {e}")
        return {}
    texts: dict[str, dict[str, bytes]] = {}
    for sid, src in man["sources"].items():
        listed = sources_file.get(sid)
        if listed is None:
            rep.fail(f"source {sid}: not in the source list")
            continue
        if listed.get("held"):
            rep.fail(f"source {sid}: is held and may not ship")
        cls = sg.CLASSES.get(src.get("class"))
        if cls is None:
            rep.fail(f"source {sid}: class {src.get('class')!r} is not one the rule accepts")
            continue
        if src["class"] != listed["class"] or src["credit"] != listed["credit"]:
            rep.fail(f"source {sid}: class or credit differs from the source list")
        if src["credit"] not in cls["credit"]:
            rep.fail(f"source {sid}: credit {src['credit']!r} does not fit class {src['class']}")
        if (src["license"], src["license_name"], src["license_url"]) != (cls["spdx"], cls["name"], cls["url"]):
            rep.fail(f"source {sid}: licence name or link is not its class's")
        if src["revision"] != listed["revision"] or src["license_quote"] != listed["quote"]:
            rep.fail(f"source {sid}: revision or quoted sentence differs from the source list")
        ships = sorted(lf["save_as"] for lf in listed["licence_file"] if lf.get("ship"))
        if sorted(lf["name"] for lf in src["license_files"] if lf["shipped"]) != ships:
            rep.fail(f"source {sid}: the licence files kept are not the ones the source list ships")
        own = src["class"] == "own"
        if own and src.get("made_of", []) != listed.get("made_of", []):
            rep.fail(f"source {sid}: made of other sources than the source list says")
        for other in src.get("made_of", []):
            if man["sources"].get(other, {}).get("class") != "cc0":
                rep.fail(f"source {sid}: made of {other}, which is not a cc0 source of the manifest")
        if not own and not re.fullmatch(r"[0-9a-f]{40}", src["revision"]):
            rep.fail(f"source {sid}: revision is not a full commit id")
        for f in NAMING_FIELDS:
            if f in src:
                rep.fail(f"source {sid}: the manifest has a {f} field")
        if any("url" in lf for lf in src["license_files"]):
            rep.fail(f"source {sid}: the manifest has the address of a licence file")
        texts[sid] = {}
        for lf in src["license_files"]:
            if not lf["shipped"]:
                continue
            p = root / sg.LICENCES_DIR / sid / lf["name"]
            if not p.is_file():
                rep.fail(f"source {sid}: licence file {lf['name']} is missing")
                continue
            data = p.read_bytes()
            texts[sid][lf["name"]] = data
            if len(data) != lf["size"] or sg.sha256_bytes(data) != lf["sha256"]:
                rep.fail(f"source {sid}: {lf['name']} is not the file that was fetched")
            for need in lf["must_contain"]:
                if sg.squash(need) not in flat(data):
                    rep.fail(f"source {sid}: {lf['name']} does not say {need!r}")
            for word in sg.forbidden_in(flat(data)):
                rep.fail(f"source {sid}: {lf['name']} has {word!r}, a condition the rule refuses")
        if own:
            pass  # under the project's own licence
        elif not texts[sid]:
            rep.fail(f"source {sid}: no licence text saved")
        elif not any(n in flat(d) for d in texts[sid].values() for n in cls["names"]):
            rep.fail(f"source {sid}: no saved text names {cls['name']}")
        if src["license_quote_from"] in texts[sid] and \
                sg.squash(src["license_quote"]) not in flat(texts[sid][src["license_quote_from"]]):
            rep.fail(f"source {sid}: the quoted sentence is not in {src['license_quote_from']}")
    extra = sorted(p.name for p in (root / sg.LICENCES_DIR).iterdir() if p.name not in man["sources"])
    if extra:
        rep.fail(f"licence folders without a source in the manifest: {extra}")

    for zid, r in rows.items():
        for f in ROW_FIELDS:
            if f not in r or r[f] in ("", None):
                rep.fail(f"{zid}: manifest field {f} is empty")
        for f in NAMING_FIELDS:
            if f in r:
                rep.fail(f"{zid}: the manifest row has a {f} field")
        src = man["sources"].get(r.get("source_id"))
        if src is None:
            rep.fail(f"{zid}: source {r.get('source_id')} is not in the manifest's sources")
            continue
        same = (("source_revision", "revision"), ("source_class", "class"), ("credit", "credit"),
                ("license", "license"), ("license_name", "license_name"),
                ("license_url", "license_url"), ("license_quote", "license_quote"),
                ("license_quote_from", "license_quote_from"))
        for a, b in same:
            if r.get(a) != src[b]:
                rep.fail(f"{zid}: {a} differs from its source's")
        if not re.fullmatch(r"[0-9a-f]{64}", r.get("sha256_original", "")):
            rep.fail(f"{zid}: no hash of the original")
        if not isinstance(r.get("original_size"), int) or r["original_size"] <= 0:
            rep.fail(f"{zid}: no size of the original")
        if not (root / r.get("license_text", "missing")).exists():
            rep.fail(f"{zid}: no saved licence text at {r.get('license_text')}")
        if not re.fullmatch(r"\d{4}-\d{2}-\d{2}", r.get("date_downloaded", "")):
            rep.fail(f"{zid}: no download date")
    recipe = sg.load_recipe(root / sg.RECIPE_FILE)
    wanted = {z["id"]: (z["source"], z["orig"]) for ins in recipe["instruments"] for z in ins["zones"]}
    for zid, r in rows.items():
        if wanted.get(zid) != (r.get("source_id"), r.get("sha256_original")):
            rep.fail(f"{zid}: the recipe names another source or original than the manifest")
    if len(rep.errors) == before:
        by_class = {}
        for s in man["sources"].values():
            by_class[s["class"]] = by_class.get(s["class"], 0) + 1
        rep.ok(f"provenance: {len(rows)} complete rows, {len(man['sources'])} sources ("
               + ", ".join(f"{n} {c}" for c, n in sorted(by_class.items()))
               + "), licence texts saved, unchanged and free of refused conditions")
    return texts


def check_credits(bank: dict, man: dict, texts: dict, root: Path, rep: Report) -> None:
    before = len(rep.errors)
    try:
        credits = sgcredits.load_credits(root / sg.CREDITS_FILE)
        lines = sgcredits.app_lines(man, credits)
        names = sgcredits.titles(man, credits, texts)
        want_md = sgcredits.markdown(man, credits, texts)
        want_c = sgcredits.c_source(man, credits)
    except ValueError as e:
        rep.fail(str(e))
        return
    credited = sgcredits.credited_sources(man)
    if credited != man.get("credited_sources"):
        rep.fail("credits: the manifest's list of credited sources is not its sources with a credit")
    stringed = sgcredits.string_sources(man)
    if stringed != man.get("credit_strings"):
        rep.fail("credits: the manifest's list of credit strings is not its sources that require credit")
    for sid in credited:
        if sid not in credits:
            rep.fail(f"credits: {sid} carries a credit and has no entry in credits.toml")
    for sid in credits:
        if sid not in man["sources"]:
            rep.fail(f"credits: credits.toml has {sid}, which ships nothing")
    for sid in credited:
        if not texts.get(sid):
            rep.fail(f"credits: {sid} has a credit line and no saved licence text")
    for mi in man["instruments"]:
        src = man["sources"].get(mi["source"])
        if src is None:
            rep.fail(f"{mi['id']}: source {mi['source']} is not in the manifest")
            continue
        zone_sources = {r["source_id"] for r in man["samples"] if r["instrument"] == mi["id"]}
        if zone_sources != {mi["source"]}:
            rep.fail(f"{mi['id']}: zones from {sorted(zone_sources)}, instrument says {mi['source']}")
        if mi["class"] != src["class"] or mi["credit"] != src["credit"]:
            rep.fail(f"{mi['id']}: class or credit is not its source's")
        needs = src["class"].startswith("cc-by")
        if needs and mi["credit"] != "required":
            rep.fail(f"{mi['id']}: an attribution source without credit = required")
        if mi["credit"] != "required":
            if mi["credit_index"] is not None:
                rep.fail(f"{mi['id']}: credit is {mi['credit']} and it points at a string of the program; "
                         f"only a required credit has one")
        elif mi["credit_index"] is None or not 0 <= mi["credit_index"] < len(lines) \
                or stringed[mi["credit_index"]] != mi["source"] or not lines[mi["credit_index"]].strip():
            rep.fail(f"{mi['id']}: no credit line for its source {mi['source']}")
    for bi in bank["instruments"]:
        if bi["credit"] != "required" and bi["credit_index"] is not None:
            rep.fail(f"bank: instrument {bi['name']!r} has credit {bi['credit']} and points at a string")
    generated = sorted(p for p in (root / sg.DATA_DIR).iterdir() if p.is_file())
    for p in generated:
        for hit in sgcredits.creator_hits(p.read_bytes().decode("utf-8", errors="replace"), man, credits):
            rep.fail(f"credits: {p.relative_to(root).as_posix()} holds {hit}, a credit by courtesy; "
                     f"it belongs in CREDITS.md only")
    if bank["defines"].get("SC_SMP_CREDIT_COUNT") != str(max(1, len(lines))):
        rep.fail("credits: SC_SMP_CREDIT_COUNT is not the number of credit lines")
    if bank["credits_text"] is None:
        rep.fail("credits: sc_smp_credits.c is missing")
    elif bank["credits_text"] != want_c or sgcredits.parse_c_source(bank["credits_text"]) != (lines or [""]):
        rep.fail("credits: the credit strings in sc_smp_credits.c are not what the generator writes")
    md = root / sg.CREDITS_MD
    if not md.is_file():
        rep.fail("credits: CREDITS.md is missing")
    elif md.read_bytes() != want_md.encode("utf-8"):
        rep.fail("credits: CREDITS.md is not what the generator writes")
    for sid, cred in credits.items():
        if "title" in cred and sid in names:
            rep.note(f"credits: the title of {sid} is written in credits.toml, not taken from its saved text")
    scanned = check_titles(man, names, root, rep)
    if len(rep.errors) == before:
        req = sum(1 for mi in man["instruments"] if mi["credit"] == "required")
        cour = sum(1 for mi in man["instruments"] if mi["credit"] == "courtesy")
        guards = sum(len(g) for g in sgcredits.guarded_words(man, names).values())
        guard = sgcredits.courtesy_guard(man, credits)
        rep.ok(f"credits: {len(lines)} credit lines in the program, for the {req} instruments whose credit is "
               f"required; the {cour} credited by courtesy point at none, and none of the "
               f"{sum(len(n) for n, _ in guard.values())} names and {sum(len(w) for _, w in guard.values())} "
               f"words of their creators is in the {len(generated)} generated C files; CREDITS.md and the "
               f"bank's strings are the generator's")
        rep.ok(f"titles: {len(names)} titles and {guards} words of theirs that are not ours are in none of "
               f"{scanned[0]} generated C files nor {scanned[1]} other files of ours; only CREDITS.md and "
               f"licenses/ hold them")


def our_files(root: Path) -> tuple[list[Path], list[Path]]:
    """(the generated C, our other files of the sample work), without the two places a
    title may stand: CREDITS.md and the sources' own texts under licenses/."""
    generated = sorted(p for p in (root / sg.DATA_DIR).iterdir() if p.is_file())
    others = []
    for top in (root / sg.TOOL_DIR, root / sg.NOTICES_DIR):
        for p in sorted(top.rglob("*")):
            rel = p.relative_to(root)
            if not p.is_file() or "__pycache__" in rel.parts:
                continue
            if rel == sg.CREDITS_MD or sg.LICENCES_DIR in rel.parents:
                continue
            others.append(p)
    return generated, others


def check_titles(man: dict, names: dict, root: Path, rep: Report) -> tuple[int, int]:
    """No credit title, and no word a title brings in from outside, in the generated C
    under core/src/samples or in any other file of the sample work."""
    generated, others = our_files(root)
    for p in generated + others:
        text = p.read_bytes().decode("utf-8", errors="replace")
        for hit in sgcredits.title_hits(text, man, names):
            rep.fail(f"titles: {p.relative_to(root).as_posix()} holds {hit}; it belongs in CREDITS.md "
                     f"and licenses/ only")
    return len(generated), len(others)


def check_hashes(bank: dict, rows: dict, rep: Report) -> None:
    before = len(rep.errors)
    for zid, data in bank["arrays"].items():
        r = rows.get(zid)
        if r and sg.sha256_bytes(data) != r["sha256_shipped"]:
            rep.fail(f"{zid}: shipped data does not match its manifest hash")
        if r and r["shipped"] != f"{sg.DATA_DIR.as_posix()}/{bank['array_file'][zid]}: sc_smp_d_{zid}":
            rep.fail(f"{zid}: the manifest names another place than {bank['array_file'][zid]}")
    if len(rep.errors) == before:
        rep.ok(f"shipped hashes: {len(bank['arrays'])} arrays match the manifest")


def loop_passes(data: bytes, loop_block: int, passes: int = 3) -> list[list[int]]:
    """Decode the way a voice does, block by block with carried history, and return
    the loop's samples for each of `passes` times round."""
    blocks = len(data) // codec.BLOCK_BYTES
    h1 = h2 = 0
    out = []
    for b in range(loop_block):
        _, h1, h2 = codec.decode_block(data[b * 9: b * 9 + 9], h1, h2)
    for _ in range(passes):
        this = []
        for b in range(loop_block, blocks):
            s, h1, h2 = codec.decode_block(data[b * 9: b * 9 + 9], h1, h2)
            this.extend(s)
        out.append(this)
    return out


def check_decode(bank: dict, rows: dict, rep: Report) -> dict:
    before = len(rep.errors)
    decoded = {}
    worst = {"peak": 0, "seam": 0.0, "loops": 0}
    for z in bank["zones"]:
        zid = z["id"]
        data = bank["arrays"].get(zid)
        r = rows.get(zid)
        if data is None or r is None:
            continue
        try:
            pcm, loops = codec.decode(data)
        except ValueError as e:
            rep.fail(f"{zid}: {e}")
            continue
        decoded[zid] = pcm
        q = r["quality"]
        if len(pcm) != z["blocks"] * 16:
            rep.fail(f"{zid}: decodes to {len(pcm)} samples")
        for b in range(z["blocks"] - 1):
            if data[b * 9] & 3:
                rep.fail(f"{zid}: block {b} carries a flag before the end")
                break
        if loops != (z["loop_block"] is not None):
            rep.fail(f"{zid}: the end block's loop flag disagrees with the zone table")
        peak = max(abs(v) for v in pcm)
        worst["peak"] = max(worst["peak"], peak)
        if peak > MAX_PEAK:
            rep.fail(f"{zid}: decoded peak {peak} (clipping)")
        if peak != q["decoded_peak"]:
            rep.fail(f"{zid}: decoded peak {peak}, the manifest says {q['decoded_peak']}")
        if q["snr_db"] < MIN_SNR_DB:
            rep.fail(f"{zid}: SNR {q['snr_db']} dB is under {MIN_SNR_DB}")
        if z["loop_block"] is None:
            if r["kind"] not in ("oneshot",):
                rep.fail(f"{zid}: a {r['kind']} zone without a loop")
            continue
        worst["loops"] += 1
        lb = z["loop_block"]
        if not 0 < lb < z["blocks"]:
            rep.fail(f"{zid}: loop block {lb} out of range")
            continue
        if codec.block_filter(data, lb) != 0:
            rep.fail(f"{zid}: the loop's first block does not use filter 0")
        passes = loop_passes(data, lb)
        if not (passes[0] == passes[1] == passes[2] == pcm[lb * 16:]):
            rep.fail(f"{zid}: the loop does not decode the same on every pass")
        if not codec.loop_is_exact(data, lb) or not q["loop_exact"]:
            rep.fail(f"{zid}: loop not exact")
        if r["loop_start_sample"] != lb * 16 or r["loop_end_sample"] != len(pcm):
            rep.fail(f"{zid}: loop points differ from the manifest")
        step, kink = codec.seam_measures(pcm, lb * 16)
        worst["seam"] = max(worst["seam"], step)
        if abs(step - q["seam_step"]) > 0.002 or abs(kink - q["seam_kink"]) > 0.002:
            rep.fail(f"{zid}: seam measures {step:.3f}/{kink:.3f} differ from the manifest's")
        if step > MAX_SEAM or q["seam_step_target"] > MAX_SEAM or q["seam_kink_target"] > MAX_SEAM:
            rep.fail(f"{zid}: seam rougher than {MAX_SEAM}x the loop's own")
        if q["loop_snr_db"] < MIN_LOOP_SNR_DB:
            rep.fail(f"{zid}: loop SNR {q['loop_snr_db']} dB is under {MIN_LOOP_SNR_DB}")
        if q["first_loop_block_error_db"] > MAX_TICK_DB:
            rep.fail(f"{zid}: the loop's first block is {q['first_loop_block_error_db']} dB "
                     f"under the loop, over {MAX_TICK_DB}")
        floor = MIN_ENSEMBLE_MATCH if q.get("crossfade") == "matched" else MIN_LOOP_MATCH
        if q["loop_match"] < floor:
            rep.fail(f"{zid}: loop ends match only {q['loop_match']}")
    if len(rep.errors) == before:
        snrs = [r["quality"]["snr_db"] for r in rows.values()]
        rep.ok(f"decode: {len(decoded)} zones, {worst['loops']} loops the same on three passes; "
               f"highest peak {worst['peak']}, roughest seam {worst['seam']:.2f}x, "
               f"SNR {min(snrs):.1f} to {max(snrs):.1f} dB")
    return decoded


def check_kernel(bank: dict, man: dict, rep: Report) -> None:
    lo, hi = codec.kernel_dc_range()
    if bank["kernel"] != codec.KERNEL:
        rep.fail("the interpolation table in sc_smp_bank.c is not the formula's")
    elif man["tools"]["kernel_sha256"] != codec.kernel_sha256():
        rep.fail("the manifest's hash of the interpolation table is wrong")
    elif bank["defines"].get("SC_SMP_KERNEL_SHIFT") != str(codec.KERNEL_SHIFT):
        rep.fail("SC_SMP_KERNEL_SHIFT differs")
    else:
        rep.ok(f"interpolation table: 513 entries from the formula, weights sum to {lo}..{hi} of 2048")


def check_cache(cache: Path, rows: dict, man: dict, rep: Report) -> None:
    before = len(rep.errors)
    seen = 0
    for sid in man["sources"]:
        logp = cache / sid / "fetch-log.json"
        if not logp.is_file():
            rep.fail(f"cache: no fetch log for {sid}")
            continue
        log = sg.read_json(logp)
        if not log.get("gate", {}).get("pass"):
            rep.fail(f"cache: {sid} did not pass the licence gate")
        if log.get("revision") != man["sources"][sid]["revision"]:
            rep.fail(f"cache: {sid} was fetched at another revision")
    hashed: dict[str, str] = {}
    for zid, r in rows.items():
        p = sg.original_path(cache, r["source_id"], r["sha256_original"])
        if p is None:
            rep.fail(f"cache: original of {zid} is missing")
            continue
        seen += 1
        if str(p) not in hashed:
            hashed[str(p)] = sg.sha256_file(p)
        if hashed[str(p)] != r["sha256_original"] or p.stat().st_size != r["original_size"]:
            rep.fail(f"cache: original of {zid} does not match the manifest hash and size")
    if len(rep.errors) == before:
        rep.ok(f"cache: {seen} originals match their manifest hashes; every source passed the gate")


def check_expected(bank: dict, decoded: dict, rep: Report) -> None:
    """sc_smp_check.h holds what a C test compares a decoder with: it must be right."""
    chk = bank["check"]
    if chk is None:
        rep.fail("sc_smp_check.h is missing")
        return
    before = len(rep.errors)
    if len(chk["decoded"]) != len(bank["zones"]) or len(chk["render"]) != len(bank["zones"]):
        rep.fail("sc_smp_check.h does not have one entry per zone")
        return
    for i, z in enumerate(bank["zones"]):
        pcm = decoded.get(z["id"])
        if pcm is None:
            continue
        ls = None if z["loop_block"] is None else z["loop_block"] * 16
        render = codec.render_plain(pcm, ls, chk["step_q16"], chk["frames"])
        if chk["decoded"][i] != f"{codec.fnv1a64(pcm):016x}" or \
                chk["render"][i] != f"{codec.fnv1a64(render):016x}":
            rep.fail(f"sc_smp_check.h: wrong expected value for {z['id']}")
    if len(rep.errors) == before:
        rep.ok(f"expected decoder results in sc_smp_check.h are right for {len(bank['zones'])} zones")


def check_c(path: Path, bank: dict, decoded: dict, rep: Report) -> None:
    before = len(rep.errors)
    lines = path.read_text(encoding="ascii").split("\n")
    got = {}
    total = None
    credit_line = None
    for line in lines:
        parts = line.split()
        if len(parts) == 4 and parts[0].isdigit():
            got[int(parts[0])] = (int(parts[1]), parts[2], parts[3])
        elif parts[:1] == ["total"]:
            total = parts[1:]
        elif parts[:1] == ["credits"]:
            credit_line = parts[1:]
    if set(got) != set(range(len(bank["zones"]))):
        rep.fail(f"C check: {len(got)} zones reported, not exactly zones 0 to {len(bank['zones']) - 1}")
    for i, z in enumerate(bank["zones"]):
        pcm = decoded.get(z["id"])
        if pcm is None or i not in got:
            continue
        ls = None if z["loop_block"] is None else z["loop_block"] * 16
        render = codec.render_plain(pcm, ls, bank["check"]["step_q16"], bank["check"]["frames"])
        want = (len(pcm), f"{codec.fnv1a64(pcm):016x}", f"{codec.fnv1a64(render):016x}")
        if got[i] != want:
            rep.fail(f"C check: {z['id']} decodes or interpolates differently in C")
    size = sum(len(d) for d in bank["arrays"].values())
    if total != [str(size), str(size), str(len(bank["instruments"]))]:
        rep.fail("C check: the total line is wrong")
    strings = sgcredits.parse_c_source(bank["credits_text"] or "sc_smp_credits[SC_SMP_CREDIT_COUNT] = {\n")
    want_credit = [str(len(strings)), str(sum(1 for i in bank["instruments"] if i["credit"] == "required")),
                   str(sum(len(s) for s in strings)), "0"]
    if credit_line != want_credit:
        rep.fail(f"C check: the credits line is {credit_line}, expected {want_credit}")
    if len(rep.errors) == before:
        rep.ok(f"C check: {len(got)} zones decode and interpolate in C exactly as here")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--root", type=Path, default=sg.ROOT, help="repository root")
    ap.add_argument("--cache", type=Path, help="cache of originals (default: the usual place, if there)")
    ap.add_argument("--no-cache", action="store_true", help="skip the originals even if present")
    ap.add_argument("--rebuild", action="store_true", help="also remake everything and compare")
    ap.add_argument("--ccheck", type=Path, help="output of the C check program")
    args = ap.parse_args()

    rep = Report()
    root = args.root
    try:
        bank = sgbank.read_bank(root / sg.DATA_DIR)
        man = sg.read_json(root / sg.MANIFEST_JSON)
    except (OSError, ValueError, sgbank.BankError) as e:
        print(f"FAIL  cannot read the bank or the manifest: {e}")
        return 1
    rows = check_tables(bank, man, rep)
    texts = check_provenance(rows, man, root, rep)
    check_credits(bank, man, texts, root, rep)
    check_hashes(bank, rows, rep)
    decoded = check_decode(bank, rows, rep)
    check_kernel(bank, man, rep)
    check_expected(bank, decoded, rep)

    cache = args.cache or sg.default_cache()
    if args.no_cache:
        print("skip  originals: not asked for")
    elif cache.is_dir() and any((cache / sid).is_dir() for sid in man["sources"]):
        check_cache(cache, rows, man, rep)
    elif args.cache or args.rebuild:
        rep.fail(f"no cache of originals at {cache}")
    else:
        print(f"skip  originals: no cache at {cache}")

    if args.ccheck:
        check_c(args.ccheck, bank, decoded, rep)

    if args.rebuild and not rep.errors:
        cmd = [sys.executable, "-I", str(Path(__file__).resolve().parent / "process.py"),
               "--check", "--cache", str(cache), "--out-root", str(root)]
        done = subprocess.run(cmd, capture_output=True, text=True)
        tail = [line for line in done.stdout.strip().split("\n") if line][-3:]
        if done.returncode == 0:
            rep.ok("rebuild: " + tail[-1])
        else:
            rep.fail("rebuild: " + " / ".join(tail + [done.stderr.strip()[-300:]]))

    print(f"\n{len(rep.done)} checks passed, {len(rep.errors)} problems")
    return 1 if rep.errors else 0


if __name__ == "__main__":
    sys.exit(main())
