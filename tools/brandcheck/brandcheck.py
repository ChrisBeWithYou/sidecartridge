#!/usr/bin/env python3
"""Fail if a denylisted brand name appears in repository files or text.

The denylist stores only salted SHA-256 hashes, so the list itself contains no
brand names. Matching is case-insensitive and ignores spacing, punctuation and
camelCase/snake_case boundaries, so "Brand Name", "brand_name", "BrandName" and
"brand-name" all match the same entry.

Two entry kinds:
  w <hash>        word match: one or more whole tokens, joined, equal the term
  s <len> <hash>  substring match: the term appears anywhere in a line once
                  all non-alphanumeric characters are removed

Usage:
  brandcheck.py                 check all tracked files (or walk the tree)
  brandcheck.py FILE...         check specific files
  brandcheck.py --staged        check staged contents (pre-commit hook)
  brandcheck.py --text FILE     check a text file (e.g. a commit message)
  brandcheck.py --env VAR...    check the contents of environment variables
"""

from __future__ import annotations

import fnmatch
import hashlib
import os
import re
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
DENYLIST = HERE / "denylist.txt"

MAX_NGRAM = 4
MAX_FILE_BYTES = 2 * 1024 * 1024

# Exception 2 of the rule (README.md here): unmodified third-party license and copyright notices.
EXEMPT_PATTERNS = [
    "LICENSE*",
    "COPYING*",
    "NOTICE*",
    "*/LICENSE*",
    "*/COPYING*",
    "*/NOTICE*",
    "licenses/*",
    "*/licenses/*",
    "third_party/*",
    "tools/brandcheck/denylist.txt",
]

# Always skipped when walking a tree that is not a git repository.
WALK_SKIP_DIRS = {".git", "build", "out", "node_modules", "__pycache__"}

TOKEN_RE = re.compile(r"[A-Z]+(?=[A-Z][a-z])|[A-Z]?[a-z]+|[A-Z]+|[0-9]+")
RUN_RE = re.compile(r"[A-Za-z0-9]+")


def tokenize_runs(text: str) -> list[tuple[str, int]]:
    """Tokens with the index of the alphanumeric run they came from."""
    tokens: list[tuple[str, int]] = []
    for r, run in enumerate(RUN_RE.findall(text)):
        tokens.extend((t.lower(), r) for t in TOKEN_RE.findall(run))
    return tokens


def tokenize(text: str) -> list[str]:
    return [t for t, _ in tokenize_runs(text)]


def normalize_term(term: str) -> str:
    return "".join(tokenize(term))


def digest(salt: str, term: str) -> str:
    return hashlib.sha256((salt + term).encode("utf-8")).hexdigest()[:20]


class Denylist:
    def __init__(self, path: Path):
        self.salt = ""
        self.words: set[str] = set()
        self.subs: dict[int, set[str]] = {}
        for raw in path.read_text(encoding="utf-8").splitlines():
            line = raw.strip()
            if not line or line.startswith("#"):
                continue
            parts = line.split()
            if parts[0] == "salt:":
                self.salt = parts[1]
            elif parts[0] == "w":
                self.words.add(parts[1])
            elif parts[0] == "s":
                self.subs.setdefault(int(parts[1]), set()).add(parts[2])
        if not self.salt:
            raise SystemExit(f"brandcheck: no salt in {path}")

    def scan_line(self, line: str) -> list[str]:
        """Return the matched source fragments found in one line."""
        hits: list[str] = []
        tokens = tokenize_runs(line)
        for i in range(len(tokens)):
            joined = ""
            crosses_runs = False
            shortest = 99
            for n in range(MAX_NGRAM):
                if i + n >= len(tokens):
                    break
                tok, run = tokens[i + n]
                if n and run != tokens[i + n - 1][1]:
                    crosses_runs = True
                shortest = min(shortest, len(tok))
                joined += tok
                # Joining across spaces/punctuation needs every piece to be at
                # least 2 chars, so "m 8 bars" can't match a short name.
                if crosses_runs and shortest < 2:
                    break
                if digest(self.salt, joined) in self.words:
                    hits.append(joined)
        if self.subs:
            compact = "".join(RUN_RE.findall(line)).lower()
            for length, hashes in self.subs.items():
                for i in range(len(compact) - length + 1):
                    window = compact[i : i + length]
                    if digest(self.salt, window) in hashes:
                        hits.append(window)
        return hits


def is_exempt(rel: str) -> bool:
    rel = rel.replace("\\", "/")
    return any(fnmatch.fnmatch(rel, p) for p in EXEMPT_PATTERNS)


def git(*args: str) -> str | None:
    try:
        out = subprocess.run(
            ["git", *args], cwd=ROOT, capture_output=True, check=True
        )
    except (OSError, subprocess.CalledProcessError):
        return None
    return out.stdout.decode("utf-8", errors="replace")


def gitignore_patterns() -> list[str]:
    path = ROOT / ".gitignore"
    if not path.exists():
        return []
    pats = []
    for line in path.read_text(encoding="utf-8").splitlines():
        line = line.strip()
        if line and not line.startswith("#") and not line.startswith("!"):
            pats.append(line.lstrip("/"))
    return pats


def ignored(rel: str, pats: list[str]) -> bool:
    for p in pats:
        if p.endswith("/"):
            if rel.startswith(p) or f"/{p}" in f"/{rel}":
                return True
        elif fnmatch.fnmatch(rel, p) or fnmatch.fnmatch(Path(rel).name, p):
            return True
    return False


def all_files() -> list[str]:
    listed = git("ls-files", "-co", "--exclude-standard", "-z")
    if listed is not None:
        return [f for f in listed.split("\0") if f]
    pats = gitignore_patterns()
    files = []
    for dirpath, dirnames, filenames in os.walk(ROOT):
        dirnames[:] = [d for d in dirnames if d not in WALK_SKIP_DIRS]
        for name in filenames:
            rel = Path(dirpath, name).relative_to(ROOT).as_posix()
            if not ignored(rel, pats):
                files.append(rel)
    return files


def decode(data: bytes) -> str | None:
    if b"\0" in data[:8192] or len(data) > MAX_FILE_BYTES:
        return None
    return data.decode("utf-8", errors="replace")


def scan_text(deny: Denylist, label: str, text: str) -> int:
    found = 0
    for lineno, line in enumerate(text.splitlines(), 1):
        for hit in deny.scan_line(line):
            print(f"{label}:{lineno}: brand name ({hit!r}): {line.strip()[:120]}")
            found += 1
    return found


def scan_path_name(deny: Denylist, rel: str) -> int:
    found = 0
    for hit in deny.scan_line(rel):
        print(f"{rel}: brand name in file path ({hit!r})")
        found += 1
    return found


def main(argv: list[str]) -> int:
    deny = Denylist(DENYLIST)
    found = 0

    if argv and argv[0] == "--text":
        for path in argv[1:]:
            found += scan_text(deny, path, Path(path).read_text(encoding="utf-8", errors="replace"))
    elif argv and argv[0] == "--env":
        for var in argv[1:]:
            found += scan_text(deny, f"${var}", os.environ.get(var, ""))
    elif argv and argv[0] == "--staged":
        names = git("diff", "--cached", "--name-only", "--diff-filter=ACMR", "-z") or ""
        for rel in (f for f in names.split("\0") if f):
            if is_exempt(rel):
                continue
            found += scan_path_name(deny, rel)
            blob = subprocess.run(
                ["git", "show", f":{rel}"], cwd=ROOT, capture_output=True
            ).stdout
            text = decode(blob)
            if text is not None:
                found += scan_text(deny, rel, text)
    else:
        targets = argv or all_files()
        for rel in targets:
            rel = Path(rel).as_posix()
            if is_exempt(rel):
                continue
            found += scan_path_name(deny, rel)
            path = ROOT / rel if not Path(rel).is_absolute() else Path(rel)
            try:
                text = decode(path.read_bytes())
            except OSError:
                continue
            if text is not None:
                found += scan_text(deny, rel, text)

    if found:
        print(
            f"\nbrandcheck: {found} brand name(s) found. Replace them with generic "
            "terms (see tools/brandcheck/README.md, 'The rule')."
        )
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
