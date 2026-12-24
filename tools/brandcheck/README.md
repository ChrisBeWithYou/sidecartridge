# brandcheck

Enforces the project rule: no brand or trademark names in anything committed to the
repository. Runs as git hooks locally and in CI.

## How it works

- `denylist.txt` holds salted, truncated SHA-256 hashes of normalized terms, never plain text.
  The hashes aren't secret (common words can be guessed), they just keep names out of the repo.
- Text is split into tokens, ignoring case, spaces, punctuation and camelCase/snake_case, so
  every spelling of a listed name is caught. Long distinctive names are also matched as
  substrings.
- Exempt: license and notice files, `licenses/`, `third_party/` (unmodified third-party
  notices). Gitignored paths such as `docs/private/` are never scanned.

## Setup (once per clone)

```sh
git config core.hooksPath .githooks
```

The `pre-commit` hook checks staged files and `commit-msg` checks your message. CI checks all
files, the commit messages in each push or PR, and PR titles and descriptions.

## Commands

```sh
python3 tools/brandcheck/brandcheck.py            # check the whole repo
python3 tools/brandcheck/brandcheck.py FILE...    # check specific files
python3 tools/brandcheck/add_term.py              # add terms (hidden input)
```

In `add_term.py`, prefix a term with `s:` for substring matching. Use that only for long,
distinctive names that never appear inside ordinary words.

## False positives

There are no inline ignore comments, by design. If an ordinary word trips the check,
rephrase it. If it keeps happening, open an issue to discuss removing that entry.
