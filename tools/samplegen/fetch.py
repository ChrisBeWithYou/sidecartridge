#!/usr/bin/env python3
"""Download original sample files and each source's licence texts into the cache.

Reads the source list (pinned revisions, licence files, the sentences a licence text
must contain) and the recipe (which files of each source are wanted). For every source:

1. Fetch the licence files as they are on the source, save them unchanged.
2. Licence gate: every `require` string of every licence file must be present in
   the fetched text. A source that fails, or that is marked `held`, gets no audio.
3. Fetch the wanted files, one request per file, from the pinned revision.
4. Write `<cache>/<source>/fetch-log.json`: URL, date, size and SHA-256 of each file.

The cache lives outside version control. Requests carry a generic client name and
nothing else. Downloaded files are data: this script never opens, unpacks or runs them.

Usage:
  fetch.py                       fetch what the recipe needs
  fetch.py --recipe FILE ...     more recipes (their files are added)
  fetch.py --only SOURCE         one source
  fetch.py --include-held        also fetch sources marked held (for listening only)
  fetch.py --check               no network: re-hash the cache against the logs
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


def file_url(src: dict, rel: str) -> str:
    return src["base_url"] + urllib.parse.quote(rel, safe="/")


def wanted_files(recipes: list[dict]) -> dict[str, list[str]]:
    want: dict[str, set[str]] = {}
    for rec in recipes:
        for ins in rec["instruments"]:
            for z in ins["zones"]:
                want.setdefault(z["source"], set()).add(z["file"])
    return {k: sorted(v) for k, v in want.items()}


def flat_text(name: str, body: bytes) -> str:
    """A fetched licence text as one line of words. A saved web page is reduced to
    its visible text first (the saved copy itself stays as fetched)."""
    text = body.decode("utf-8", errors="replace")
    if name.lower().endswith((".html", ".htm")):
        text = re.sub(r"(?is)<(script|style)\b.*?</\1>", " ", text)
        text = html.unescape(re.sub(r"(?s)<[^>]*>", "", text))
    return sg.squash(text)


def gate(src: dict, texts: dict[str, bytes]) -> dict:
    """The licence gate. Every required string must be in its fetched file."""
    checks = []
    ok = True
    for lf in src["licence_file"]:
        body = texts.get(lf["save_as"])
        if body is None:
            if lf.get("optional"):
                continue
            checks.append({"file": lf["save_as"], "text": None, "found": False})
            ok = False
            continue
        flat = flat_text(lf["save_as"], body)
        for need in lf.get("require", []):
            found = sg.squash(need) in flat
            checks.append({"file": lf["save_as"], "text": need, "found": found})
            ok = ok and (found or bool(lf.get("optional")))
    quote_body = texts.get(src["quote_file"])
    quote_found = quote_body is not None and sg.squash(src["quote"]) in flat_text(
        src["quote_file"], quote_body)
    checks.append({"file": src["quote_file"], "text": src["quote"], "found": quote_found,
                   "role": "quoted sentence"})
    ok = ok and quote_found
    return {"pass": ok, "checked": today(), "checks": checks}


def fetch_source(sid: str, src: dict, files: list[str], cache: Path, log: dict) -> bool:
    sdir = cache / sid
    ldir = sdir / "licence"
    fdir = sdir / "files"
    ldir.mkdir(parents=True, exist_ok=True)
    fdir.mkdir(parents=True, exist_ok=True)
    log.setdefault("source", sid)
    log["revision"] = src["revision"]
    log.setdefault("licence", {})
    log.setdefault("files", {})

    texts: dict[str, bytes] = {}
    for lf in src["licence_file"]:
        name = str(sg.safe_relpath(lf["save_as"]))
        dest = ldir / name
        rec = log["licence"].get(name)
        if rec and dest.exists() and rec.get("url") == lf["url"] and sg.sha256_file(dest) == rec["sha256"]:
            texts[name] = dest.read_bytes()
            continue
        try:
            data = http_get(lf["url"])
        except Exception as e:  # noqa: BLE001
            print(f"  licence file {name}: {e}")
            if not lf.get("optional"):
                print("  a required licence file is missing: the source is not used")
            continue
        dest.write_bytes(data)
        texts[name] = data
        log["licence"][name] = {"url": lf["url"], "date": today(), "size": len(data),
                                "sha256": sg.sha256_bytes(data)}
        print(f"  licence file {name}: {len(data)} bytes")

    before = log.get("gate")
    log["gate"] = gate(src, texts)
    if before and before.get("checks") == log["gate"]["checks"] and before.get("pass") == log["gate"]["pass"]:
        log["gate"]["checked"] = before["checked"]  # same texts, same answer: keep the date
    for c in log["gate"]["checks"]:
        mark = "found" if c["found"] else "MISSING"
        print(f"  gate {mark}: {c['file']}: {c['text']!r}")
    if not log["gate"]["pass"]:
        print(f"  {sid}: licence gate FAILED, no audio is fetched")
        return False

    for rel in files:
        relp = sg.safe_relpath(rel)
        dest = fdir / relp
        url = file_url(src, rel)
        rec = log["files"].get(rel)
        if rec and dest.exists() and rec.get("url") == url and dest.stat().st_size == rec["size"]:
            continue
        data = http_get(url)
        if data[:40].startswith(b"version https://git-lfs"):
            raise RuntimeError(f"{url} is a large-file pointer, not the file")
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(data)
        log["files"][rel] = {"url": url, "date": today(), "size": len(data),
                             "sha256": sg.sha256_bytes(data)}
        print(f"  {rel}: {len(data)} bytes")
    return True


def check_cache(sources: dict, cache: Path) -> int:
    bad = 0
    for sid in sources:
        logp = cache / sid / "fetch-log.json"
        if not logp.exists():
            continue
        log = sg.read_json(logp)
        for group, sub in (("licence", "licence"), ("files", "files")):
            for rel, rec in log.get(group, {}).items():
                p = cache / sid / sub / sg.safe_relpath(rel)
                if not p.exists():
                    print(f"{sid}: missing {rel}")
                    bad += 1
                elif sg.sha256_file(p) != rec["sha256"]:
                    print(f"{sid}: hash differs for {rel}")
                    bad += 1
        print(f"{sid}: gate {'pass' if log.get('gate', {}).get('pass') else 'FAIL'}, "
              f"{len(log.get('files', {}))} files")
    return bad


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--cache", type=Path, default=sg.default_cache())
    ap.add_argument("--sources", type=Path, default=sg.ROOT / sg.SOURCES_FILE)
    ap.add_argument("--recipe", type=Path, action="append")
    ap.add_argument("--only")
    ap.add_argument("--include-held", action="store_true")
    ap.add_argument("--check", action="store_true")
    args = ap.parse_args()

    sources = sg.load_sources(args.sources)
    if args.check:
        return 1 if check_cache(sources, args.cache) else 0

    recipes = [sg.load_recipe(p) for p in (args.recipe or [sg.ROOT / sg.RECIPE_FILE])]
    want = wanted_files(recipes)
    failed = 0
    for sid, files in sorted(want.items()):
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
        print(f"{sid}: {len(files)} files wanted, revision {src['revision']}")
        logp = args.cache / sid / "fetch-log.json"
        log = sg.read_json(logp) if logp.exists() else {}
        try:
            ok = fetch_source(sid, src, files, args.cache, log)
        finally:
            sg.write_json(logp, log)
        failed += 0 if ok else 1
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
