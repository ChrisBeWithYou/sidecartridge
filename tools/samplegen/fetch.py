#!/usr/bin/env python3
"""Fetch the originals the recipe needs, and each source's own licence text.

What it does, per source:
  1. fetches the licence files named in the source list, as they are at the source;
  2. runs the licence gate on what it has just fetched: the class must be one the
     rule accepts, every `require` string and the quoted sentence must be in the
     fetched text, and no text may carry a condition the rule refuses. A source that
     fails, or that is marked `held`, gets no audio;
  3. fetches the wanted originals, each from a URL pinned to the source's revision,
     and checks each against the SHA-256 the recipe asks for;
  4. writes fetch-log.json (address, date, size, SHA-256 of everything fetched).

The source list and the recipe name no source and no file: a source is an id of ours
and a pinned revision, an original is a SHA-256. The addresses and the paths are in a
private map, paths.json, beside the cache (or where SC_SAMPLE_PATHS points). Without
the map, see "Without the private map" in tools/samplegen/README.md and use
--from-clone.

Everything goes to a cache outside version control (default: docs/private/
sample-originals/, or the directory in SC_SAMPLE_CACHE). Nothing fetched is executed.
Requests carry a generic User-Agent and nothing else.

Usage:
  fetch.py                         fetch everything the recipe needs
  fetch.py --only SOURCE           one source
  fetch.py --include-held          also fetch sources marked held (for listening only)
  fetch.py --check                 no network: re-hash the cache against its logs
  fetch.py --add SOURCE PATH...    fetch files not yet in the map, add them to it and
                                   print their SHA-256 (for writing a recipe)
  fetch.py --from-clone SOURCE DIR no network: take the wanted originals and licence
                                   files of SOURCE from a checkout of it in DIR
"""

from __future__ import annotations

import argparse
import datetime
import html
import re
import sys
import time
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path

# Run with "python -I": isolated mode leaves this folder off the path, so add it.
sys.path.insert(0, str(Path(__file__).resolve().parent))

import sgcommon as sg  # noqa: E402

TIMEOUT = 120
RETRIES = 3
MAX_BYTES = 64 * 1024 * 1024  # no single original is anywhere near this


def today() -> str:
    return datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%d")


def http_get(url: str) -> bytes:
    if not url.startswith("https://"):
        raise ValueError(f"only https is fetched: {url}")
    req = urllib.request.Request(url, headers={"User-Agent": sg.USER_AGENT, "Accept": "*/*"})
    last = None
    for attempt in range(RETRIES):
        try:
            with urllib.request.urlopen(req, timeout=TIMEOUT) as resp:
                data = resp.read(MAX_BYTES + 1)
                if len(data) > MAX_BYTES:
                    raise ValueError(f"larger than {MAX_BYTES} bytes: {url}")
                return data
        except (urllib.error.URLError, TimeoutError, ConnectionError) as e:
            last = e
            if isinstance(e, urllib.error.HTTPError) and e.code in (401, 403, 404, 410):
                break
            time.sleep(2 + 3 * attempt)
    raise RuntimeError(f"could not fetch {url}: {last}")


def file_url(place: dict, rel: str) -> str:
    return place["base_url"] + urllib.parse.quote(rel, safe="/")


def wanted_files(recipes: list[dict]) -> dict[str, list[str]]:
    """Source id -> the SHA-256 of every original the recipes take from it."""
    want: dict[str, set[str]] = {}
    for rec in recipes:
        for ins in rec["instruments"]:
            for z in ins["zones"]:
                want.setdefault(z["source"], set()).add(z["orig"])
    return {k: sorted(v) for k, v in want.items()}


def flat_text(name: str, body: bytes) -> str:
    """A fetched licence text as one line of words. A saved web page is reduced to
    its visible text first (the saved copy itself stays as fetched)."""
    text = body.decode("utf-8", errors="replace")
    if name.lower().endswith((".html", ".htm")):
        text = re.sub(r"(?is)<(script|style)\b.*?</\1>", " ", text)
        text = html.unescape(re.sub(r"(?s)<[^>]*>", "", text))
    return sg.squash(text)


def gate(src: dict, texts: dict[str, bytes], shipped_only: bool = False) -> dict:
    """The licence gate, on the texts just fetched.

    shipped_only: the texts come from a checkout of the source, which has its licence
    file and readme but not its maker's web page. Files that are not kept in the
    repository (no `ship`) are then left out, and so is the quoted sentence if it is
    from one of them; the log says so.

    - the class is one of sgcommon.CLASSES (the loader has refused any other);
    - every `require` string is in its file, and the quoted sentence is in its file;
    - some file that travels with the samples names the class's licence;
    - no text read has a word of a condition the rule refuses, whether it travels with
      the samples or not (a maker's web page counts as much as the licence file).
    """
    checks = []
    ok = True
    cls = sg.CLASSES[src["class"]]
    named = False
    for lf in src["licence_file"]:
        body = texts.get(lf["save_as"])
        if body is None:
            if lf.get("optional") or (shipped_only and not lf.get("ship")):
                continue
            checks.append({"file": lf["save_as"], "text": None, "found": False})
            ok = False
            continue
        flat = flat_text(lf["save_as"], body)
        for need in lf.get("require", []):
            found = sg.squash(need) in flat
            checks.append({"file": lf["save_as"], "text": need, "found": found})
            ok = ok and (found or bool(lf.get("optional")))
        if lf.get("ship"):
            named = named or any(n in flat for n in cls["names"])
        for word in sg.forbidden_in(flat):
            checks.append({"file": lf["save_as"], "text": word, "found": True,
                           "role": "refused condition"})
            ok = False
    checks.append({"file": "(shipped texts)", "text": " / ".join(cls["names"]), "found": named,
                   "role": "licence named"})
    ok = ok and named
    quote_body = texts.get(src["quote_file"])
    quote_shipped = any(lf["save_as"] == src["quote_file"] and lf.get("ship") for lf in src["licence_file"])
    if quote_body is not None or not shipped_only or quote_shipped:
        quote_found = quote_body is not None and sg.squash(src["quote"]) in flat_text(
            src["quote_file"], quote_body)
        checks.append({"file": src["quote_file"], "text": src["quote"], "found": quote_found,
                       "role": "quoted sentence"})
        ok = ok and quote_found
    out = {"pass": ok, "class": src["class"], "checked": today(), "checks": checks}
    if shipped_only:
        out["scope"] = "the texts of a checkout only"
    return out


def run_gate(sid: str, src: dict, texts: dict[str, bytes], log: dict, shipped_only: bool = False) -> bool:
    before = log.get("gate")
    log["gate"] = gate(src, texts, shipped_only)
    if before and before.get("checks") == log["gate"]["checks"] and before.get("pass") == log["gate"]["pass"]:
        log["gate"]["checked"] = before["checked"]  # same texts, same answer: keep the date
    for c in log["gate"]["checks"]:
        if c.get("role") == "refused condition":
            mark = "REFUSED"
        else:
            mark = "found" if c["found"] else "MISSING"
        print(f"  gate {mark}: {c['file']}: {c['text']!r}")
    if not log["gate"]["pass"]:
        print(f"  {sid}: licence gate FAILED, no audio is taken")
    return log["gate"]["pass"]


def start_log(sid: str, src: dict, cache: Path, log: dict) -> tuple[Path, Path]:
    ldir = cache / sid / "licence"
    fdir = cache / sid / "files"
    ldir.mkdir(parents=True, exist_ok=True)
    fdir.mkdir(parents=True, exist_ok=True)
    log.setdefault("source", sid)
    if log.get("revision") not in (None, src["revision"]):
        raise RuntimeError(f"{sid}: the cache holds revision {log['revision']}; move it away first")
    log["revision"] = src["revision"]
    log.setdefault("licence", {})
    log.setdefault("files", {})
    return ldir, fdir


def fetch_licence(sid: str, src: dict, place: dict, cache: Path, log: dict) -> bool:
    ldir, _ = start_log(sid, src, cache, log)
    texts: dict[str, bytes] = {}
    for lf in src["licence_file"]:
        name = str(sg.safe_relpath(lf["save_as"]))
        dest = ldir / name
        url = place.get("licence_urls", {}).get(name)
        rec = log["licence"].get(name)
        if rec and dest.exists() and sg.sha256_file(dest) == rec["sha256"] and url in (None, rec.get("url")):
            texts[name] = dest.read_bytes()
            continue
        if url is None:
            print(f"  licence file {name}: no address in the private map")
            continue
        try:
            data = http_get(url)
        except Exception as e:  # noqa: BLE001
            print(f"  licence file {name}: {e}")
            if not lf.get("optional"):
                print("  a required licence file is missing: the source is not used")
            continue
        dest.write_bytes(data)
        texts[name] = data
        log["licence"][name] = {"url": url, "date": today(), "size": len(data),
                                "sha256": sg.sha256_bytes(data)}
        print(f"  licence file {name}: {len(data)} bytes")
    return run_gate(sid, src, texts, log)


def fetch_one(place: dict, rel: str, fdir: Path) -> tuple[bytes, str]:
    url = file_url(place, rel)
    data = http_get(url)
    if data[:40].startswith(b"version https://git-lfs"):
        raise RuntimeError(f"{url} is a large-file pointer, not the file")
    dest = fdir / sg.safe_relpath(rel)
    dest.parent.mkdir(parents=True, exist_ok=True)
    dest.write_bytes(data)
    return data, url


def is_cached(fdir: Path, sha: str, rec: dict | None) -> bool:
    """True when the logged original is there and still has its hash."""
    if rec is None:
        return False
    p = fdir / sg.safe_relpath(rec["path"])
    return p.is_file() and sg.sha256_file(p) == sha


def fetch_source(sid: str, src: dict, place: dict, hashes: list[str], cache: Path, log: dict) -> bool:
    if not fetch_licence(sid, src, place, cache, log):
        return False
    fdir = cache / sid / "files"
    ok = True
    for sha in hashes:
        known = place.get("files", {}).get(sha)
        if is_cached(fdir, sha, log["files"].get(sha)):
            continue
        if known is None:
            print(f"  {sha[:16]}: not in the private map (see --from-clone)")
            ok = False
            continue
        data, url = fetch_one(place, known["path"], fdir)
        if sg.sha256_bytes(data) != sha:
            (fdir / sg.safe_relpath(known["path"])).unlink()
            print(f"  {sha[:16]}: what the address gave has another hash; not kept")
            ok = False
            continue
        log["files"][sha] = {"path": known["path"], "url": url, "date": today(), "size": len(data)}
        print(f"  {sha[:16]}  {len(data):9d}  {known['path']}")
    return ok


def add_files(sid: str, src: dict, pmap: dict, rels: list[str], cache: Path, log: dict) -> bool:
    """Fetch files by path, put them in the private map and say what their hashes are."""
    place = pmap["sources"][sid]
    if not fetch_licence(sid, src, place, cache, log):
        return False
    fdir = cache / sid / "files"
    place.setdefault("files", {})
    have = {v["path"]: k for k, v in place["files"].items()}
    for rel in rels:
        sha = have.get(rel)
        if sha and sha in log["files"] and (fdir / sg.safe_relpath(rel)).is_file():
            print(f"{sha}  {place['files'][sha]['size']:9d}  {rel}")
            continue
        data, url = fetch_one(place, rel, fdir)
        sha = sg.sha256_bytes(data)
        place["files"][sha] = {"path": rel, "size": len(data)}
        log["files"][sha] = {"path": rel, "url": url, "date": today(), "size": len(data)}
        print(f"{sha}  {len(data):9d}  {rel}")
    return True


def from_clone(sid: str, src: dict, hashes: list[str], clone: Path, cache: Path, log: dict) -> bool:
    """Take licence files and wanted originals from a checkout of the source at its
    pinned revision. Files are found by size and SHA-256, whatever they are called."""
    ldir, fdir = start_log(sid, src, cache, log)
    texts: dict[str, bytes] = {}
    for lf in src["licence_file"]:
        name = str(sg.safe_relpath(lf["save_as"]))
        p = clone / name
        if p.is_file():
            data = p.read_bytes()
            (ldir / name).write_bytes(data)
            texts[name] = data
            log["licence"][name] = {"url": f"checkout at {src['revision']}", "date": today(),
                                    "size": len(data), "sha256": sg.sha256_bytes(data)}
        elif (ldir / name).is_file():
            texts[name] = (ldir / name).read_bytes()
    # The checkout must be the revision the repository's notices were taken from.
    for lf in src["licence_file"]:
        kept = sg.ROOT / sg.LICENCES_DIR / sid / lf["save_as"]
        if lf.get("ship") and kept.is_file() and texts.get(lf["save_as"]) != kept.read_bytes():
            print(f"  {lf['save_as']} in the checkout is not the text kept in {sg.LICENCES_DIR.as_posix()}/{sid}/: "
                  f"is the checkout at {src['revision']}?")
            return False
    if not run_gate(sid, src, texts, log, shipped_only=True):
        return False
    want = {s for s in hashes if not is_cached(fdir, s, log["files"].get(s))}
    found = 0
    for p in sorted(clone.rglob("*")):
        if not want:
            break
        if not p.is_file() or ".git" in p.parts or p.suffix.lower() not in (".wav", ".flac"):
            continue
        sha = sg.sha256_file(p)
        if sha in want:
            rel = p.relative_to(clone).as_posix()
            dest = fdir / sg.safe_relpath(rel)
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(p.read_bytes())
            log["files"][sha] = {"path": rel, "url": f"checkout at {src['revision']}",
                                 "date": today(), "size": p.stat().st_size}
            want.discard(sha)
            found += 1
    print(f"  {found} originals taken from the checkout, {len(want)} not found")
    for sha in sorted(want):
        print(f"  not found: {sha}")
    return not want


def check_cache(sources: dict, cache: Path) -> int:
    bad = 0
    for sid in sources:
        logp = cache / sid / "fetch-log.json"
        if not logp.exists():
            continue
        log = sg.read_json(logp)
        for name, rec in log.get("licence", {}).items():
            p = cache / sid / "licence" / sg.safe_relpath(name)
            if not p.exists():
                print(f"{sid}: missing {name}")
                bad += 1
            elif sg.sha256_file(p) != rec["sha256"]:
                print(f"{sid}: hash differs for {name}")
                bad += 1
        for sha, rec in log.get("files", {}).items():
            p = cache / sid / "files" / sg.safe_relpath(rec["path"])
            if not p.exists():
                print(f"{sid}: missing original {sha[:16]}")
                bad += 1
            elif sg.sha256_file(p) != sha:
                print(f"{sid}: hash differs for original {sha[:16]}")
                bad += 1
        gate_now = log.get("gate", {})
        print(f"{sid}: class {sources[sid]['class']}, gate {'pass' if gate_now.get('pass') else 'FAIL'}, "
              f"{len(log.get('files', {}))} originals")
    return bad


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--cache", type=Path, default=sg.default_cache())
    ap.add_argument("--paths", type=Path, help="the private map (default: paths.json in the cache)")
    ap.add_argument("--sources", type=Path, default=sg.ROOT / sg.SOURCES_FILE)
    ap.add_argument("--recipe", type=Path, action="append")
    ap.add_argument("--only")
    ap.add_argument("--include-held", action="store_true")
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--add", nargs="+", metavar=("SOURCE", "PATH"))
    ap.add_argument("--from-clone", nargs=2, metavar=("SOURCE", "DIR"))
    args = ap.parse_args()

    sources = sg.load_sources(args.sources)
    if args.check:
        return 1 if check_cache(sources, args.cache) else 0

    paths_file = args.paths or sg.default_paths(args.cache)
    pmap = sg.load_paths(paths_file)
    recipes = [sg.load_recipe(p) for p in (args.recipe or [sg.ROOT / sg.RECIPE_FILE])]
    want = wanted_files(recipes)

    def with_log(sid: str, work) -> bool:
        logp = args.cache / sid / "fetch-log.json"
        log = sg.read_json(logp) if logp.exists() else {}
        try:
            return work(log)
        finally:
            sg.write_json(logp, log)

    if args.add:
        sid, rels = args.add[0], args.add[1:]
        if sid not in sources or sid not in pmap["sources"] or not rels:
            sg.die(f"--add needs a source that is in the source list and in {paths_file}, and paths")
        try:
            ok = with_log(sid, lambda log: add_files(sid, sources[sid], pmap, rels, args.cache, log))
        finally:
            sg.write_json(paths_file, pmap)
        return 0 if ok else 1

    if args.from_clone:
        sid, clone = args.from_clone[0], Path(args.from_clone[1])
        if sid not in sources or not clone.is_dir():
            sg.die("--from-clone needs a source id from the source list and a directory")
        ok = with_log(sid, lambda log: from_clone(sid, sources[sid], want.get(sid, []), clone,
                                                  args.cache, log))
        return 0 if ok else 1

    failed = 0
    for sid, hashes in sorted(want.items()):
        if args.only and sid != args.only:
            continue
        if sid not in sources:
            print(f"{sid}: not in the source list, skipped")
            failed += 1
            continue
        src = sources[sid]
        if src.get("held") and not args.include_held:
            print(f"{sid}: held ({src['held']}), skipped")
            continue
        place = pmap["sources"].get(sid)
        if place is None:
            print(f"{sid}: not in the private map {paths_file}; use --from-clone")
            failed += 1
            continue
        print(f"{sid}: {len(hashes)} originals wanted, revision {src['revision']}")
        ok = with_log(sid, lambda log: fetch_source(sid, src, place, hashes, args.cache, log))
        failed += 0 if ok else 1
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
