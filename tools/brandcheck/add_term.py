#!/usr/bin/env python3
"""Add brand names to the denylist without writing them in plain text.

Terms are read with hidden input, so they don't land in shell history.
Enter one term per prompt, blank line to finish.

Word mode (default) matches whole tokens: right for short or ambiguous
names. Substring mode (prefix the term with "s:") matches anywhere in a line:
use it only for long, distinctive names that never occur inside normal words.
"""

from __future__ import annotations

import getpass
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from brandcheck import DENYLIST, Denylist, digest, normalize_term  # noqa: E402


def main() -> int:
    deny = Denylist(DENYLIST)
    new_lines: list[str] = []
    while True:
        raw = getpass.getpass("term (blank to finish, 's:' prefix for substring): ").strip()
        if not raw:
            break
        substring = raw.startswith("s:")
        term = normalize_term(raw[2:] if substring else raw)
        if not term:
            print("  nothing left after normalizing, skipped")
            continue
        h = digest(deny.salt, term)
        if substring:
            if h in deny.subs.get(len(term), set()):
                print("  already listed")
                continue
            line = f"s {len(term)} {h}"
        else:
            if h in deny.words:
                print("  already listed")
                continue
            line = f"w {h}"
        new_lines.append(line)
        print("  added")
    if new_lines:
        with DENYLIST.open("a", encoding="utf-8") as f:
            f.write("\n".join(new_lines) + "\n")
        print(f"{len(new_lines)} term(s) written to {DENYLIST.name}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
