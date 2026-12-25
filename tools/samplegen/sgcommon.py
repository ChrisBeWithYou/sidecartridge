"""Shared helpers for the sample tooling: paths, the source list, the recipe, hashes.

Nothing here touches the network or parses audio.
"""

from __future__ import annotations

import hashlib
import json
import os
import sys
import tomllib
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent

NOTICES_DIR = Path("third_party") / "samples"
DATA_DIR = Path("core") / "src" / "samples"
SOURCES_FILE = NOTICES_DIR / "sources.toml"
RECIPE_FILE = NOTICES_DIR / "recipe.toml"
MANIFEST_JSON = NOTICES_DIR / "manifest.json"
MANIFEST_MD = NOTICES_DIR / "MANIFEST.md"
LICENCES_DIR = NOTICES_DIR / "licenses"

CACHE_ENV = "SC_SAMPLE_CACHE"
USER_AGENT = "sample-fetch/1.0"

NOTE_NAMES = ("c", "cs", "d", "ds", "e", "f", "fs", "g", "gs", "a", "as", "b")


def default_cache() -> Path:
    """The cache of originals: outside version control, never inside a tracked folder."""
    env = os.environ.get(CACHE_ENV)
    if env:
        return Path(env)
    return ROOT / "docs" / "private" / "sample-originals"


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def load_toml(path: Path) -> dict:
    with open(path, "rb") as f:
        return tomllib.load(f)


def write_json(path: Path, obj) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    text = json.dumps(obj, indent=1, ensure_ascii=False, sort_keys=False) + "\n"
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)


def read_json(path: Path):
    with open(path, "r", encoding="utf-8") as f:
        return json.load(f)


def write_text(path: Path, text: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)


def note_name(key: int) -> str:
    """MIDI key to a lower-case name for ids: 60 -> c4, 61 -> cs4."""
    return f"{NOTE_NAMES[key % 12]}{key // 12 - 1}"


def note_hz(key: float) -> float:
    return 440.0 * 2.0 ** ((key - 69) / 12.0)


def safe_relpath(rel: str) -> Path:
    """A path from a source list, checked so it cannot leave its directory."""
    p = Path(rel)
    if p.is_absolute() or p.drive or any(part in ("..", "") for part in p.parts):
        raise ValueError(f"unsafe path in a source list: {rel!r}")
    for part in p.parts:
        if part.endswith((".", " ")) or any(c in part for c in '<>:"|?*\\'):
            raise ValueError(f"unsafe path in a source list: {rel!r}")
    return p


def squash(text: str) -> str:
    """Whitespace-normalised text, for finding a quoted sentence in a fetched file."""
    return " ".join(text.split())


def load_sources(path: Path) -> dict:
    data = load_toml(path)
    sources = data.get("source", {})
    for sid, src in sources.items():
        for key in ("name", "origin", "revision", "base_url", "author", "licence",
                    "licence_name", "licence_url", "quote", "quote_file"):
            if key not in src:
                raise ValueError(f"source {sid}: missing {key}")
        if not src.get("licence_file"):
            raise ValueError(f"source {sid}: no licence_file entries")
    return sources


def load_recipe(path: Path) -> dict:
    """The recipe with every zone's parameters resolved: defaults, then the
    instrument's, then the zone's own."""
    data = load_toml(path)
    base = dict(data.get("defaults", {}))
    out = {"instruments": []}
    seen_ids = set()
    for ins in data.get("instrument", []):
        ins_defaults = dict(base)
        ins_defaults.update(ins.get("defaults", {}))
        zones = []
        for z in ins.get("zone", []):
            zp = dict(ins_defaults)
            zp.update(z)
            if "source" not in zp:
                zp["source"] = ins.get("source")
            if "prefix" in ins and "file" in zp:
                zp["file"] = ins["prefix"] + zp["file"]
            ins_kind = ins.get("kind", "sustain")
            zp["kind"] = zp.get("kind", "oneshot" if ins_kind == "kit" else ins_kind)
            if "id" not in zp:
                if "slot" in zp:
                    zp["id"] = f"{ins['id']}_{zp['slot']}"
                else:
                    zp["id"] = f"{ins['id']}_{note_name(int(zp['root']))}"
            if zp["id"] in seen_ids:
                raise ValueError(f"duplicate zone id {zp['id']}")
            seen_ids.add(zp["id"])
            zones.append(zp)
        out["instruments"].append({
            "id": ins["id"],
            "name": ins["name"],
            "kind": ins.get("kind", "sustain"),
            "range": ins.get("range"),
            "zones": zones,
        })
    return out


def die(msg: str) -> "NoReturn":  # noqa: F821
    print(f"error: {msg}", file=sys.stderr)
    sys.exit(1)
