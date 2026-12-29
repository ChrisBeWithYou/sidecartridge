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

TOOL_DIR = Path("tools") / "samplegen"
NOTICES_DIR = Path("third_party") / "samples"
DATA_DIR = Path("core") / "src" / "samples"
SOURCES_FILE = NOTICES_DIR / "sources.toml"
RECIPE_FILE = NOTICES_DIR / "recipe.toml"
MANIFEST_JSON = NOTICES_DIR / "manifest.json"
MANIFEST_MD = NOTICES_DIR / "MANIFEST.md"
LICENCES_DIR = NOTICES_DIR / "licenses"

OWN_FILE = NOTICES_DIR / "own.toml"
CREDITS_FILE = NOTICES_DIR / "credits.toml"
CREDITS_MD = NOTICES_DIR / "CREDITS.md"

CACHE_ENV = "SC_SAMPLE_CACHE"
PATHS_ENV = "SC_SAMPLE_PATHS"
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


# The licence classes the gate accepts, and nothing else: a public-domain dedication,
# or attribution alone. `credit` lists what a source of that class may ask of us.
CLASSES = {
    "cc0": {
        "spdx": "CC0-1.0",
        "name": "Creative Commons CC0 1.0 Universal",
        "url": "https://creativecommons.org/publicdomain/zero/1.0/",
        "names": ("CC0 1.0 Universal",),
        "credit": ("none", "courtesy"),
    },
    "cc-by-3.0": {
        "spdx": "CC-BY-3.0",
        "name": "Creative Commons Attribution 3.0 Unported",
        "url": "https://creativecommons.org/licenses/by/3.0/",
        "names": ("Attribution 3.0 Unported",),
        "credit": ("required",),
    },
    "cc-by-4.0": {
        "spdx": "CC-BY-4.0",
        "name": "Creative Commons Attribution 4.0 International",
        "url": "https://creativecommons.org/licenses/by/4.0/",
        "names": ("Attribution 4.0 International", "CC BY 4.0"),
        "credit": ("required",),
    },
    # Made here by own.py, from our own engines or from cc0 sources (made_of). It is under the
    # project's own licence and has no texts of its own to keep.
    "own": {
        "spdx": "own",
        "name": "the project's own licence",
        "url": "LICENSE",
        "names": (),
        "credit": ("none",),
    },
}
OWN_QUOTE = "made by tools/samplegen/own.py"

# Words of a condition the rule does not accept. A licence or readme text of a source
# that has one of them is refused, whatever else it says. Case matters: "ShareAlike" is
# a licence element, "non-commercial use" in a sentence granting it is not.
FORBIDDEN = (
    "NonCommercial", "Non-Commercial", "NoDerivatives", "NoDerivs", "No Derivatives",
    "ShareAlike", "Share Alike", "Share-Alike", "BY-NC", "BY-SA", "BY-ND", "CC-SA",
    "CC-NC", "GNU General Public License", "GNU GENERAL PUBLIC LICENSE",
    "GNU Lesser General Public License",
)

# Keys that would put a maker's or a product's name, or an address with one in it,
# into the source list. They live in the private map instead (see paths.json below).
PRIVATE_KEYS = ("name", "origin", "base_url", "author", "repo", "url", "licence_url")


def load_sources(path: Path) -> dict:
    """The public source list: ids of ours, the licence class, the pinned revision and
    the sentences the gate looks for. No names and no addresses of the sources."""
    data = load_toml(path)
    sources = data.get("source", {})
    for sid, src in sources.items():
        if src.get("class") == "own":
            if src.get("licence_file") or "quote" in src:
                raise ValueError(f"source {sid}: a source of our own has no licence texts")
            for other in src.get("made_of", []):
                if sources.get(other, {}).get("class") != "cc0" or sources[other].get("held"):
                    raise ValueError(f"source {sid}: made of {other}, which is not a cc0 source we use")
            src.update({"quote": OWN_QUOTE, "quote_file": "tools/samplegen/README.md", "licence_file": []})
        for key in ("what", "class", "credit", "revision", "quote", "quote_file"):
            if key not in src:
                raise ValueError(f"source {sid}: missing {key}")
        for key in PRIVATE_KEYS:
            if key in src or any(key in lf for lf in src.get("licence_file", [])):
                raise ValueError(f"source {sid}: {key} belongs in the private map, not here")
        cls = CLASSES.get(src["class"])
        if cls is None:
            raise ValueError(f"source {sid}: class {src['class']!r} is not one the rule accepts")
        if src["credit"] not in cls["credit"]:
            raise ValueError(f"source {sid}: credit {src['credit']!r} does not fit class {src['class']}")
        if not src.get("licence_file") and src["class"] != "own":
            raise ValueError(f"source {sid}: no licence_file entries")
        src["licence"] = cls["spdx"]
        src["licence_name"] = cls["name"]
        src["licence_url"] = cls["url"]
    return sources


def default_paths(cache: Path) -> Path:
    """The private map: where each source is and what each original is called there."""
    env = os.environ.get(PATHS_ENV)
    return Path(env) if env else cache / "paths.json"


def load_paths(path: Path) -> dict:
    if not path.is_file():
        return {"sources": {}}
    data = read_json(path)
    data.setdefault("sources", {})
    return data


def original_path(cache: Path, source: str, sha256: str) -> Path | None:
    """Where the cache holds an original, found through its source's fetch log."""
    logp = cache / source / "fetch-log.json"
    if not logp.is_file():
        return None
    rec = read_json(logp).get("files", {}).get(sha256)
    if rec is None:
        return None
    p = cache / source / "files" / safe_relpath(rec["path"])
    return p if p.is_file() else None


def forbidden_in(text: str) -> list[str]:
    return [w for w in FORBIDDEN if w in text]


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
            orig = zp.get("orig", "")
            if len(orig) != 64 or any(c not in "0123456789abcdef" for c in orig):
                raise ValueError(f"instrument {ins['id']}: a zone needs orig, the SHA-256 of its original")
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
        if len({z["source"] for z in zones}) > 1:
            raise ValueError(f"instrument {ins['id']}: every zone must come from one source")
        out["instruments"].append({
            "id": ins["id"],
            "name": ins["name"],
            "kind": ins.get("kind", "sustain"),
            "range": ins.get("range"),
            "source": zones[0]["source"] if zones else ins.get("source"),
            "zones": zones,
        })
    return out


def die(msg: str) -> "NoReturn":  # noqa: F821
    print(f"error: {msg}", file=sys.stderr)
    sys.exit(1)
