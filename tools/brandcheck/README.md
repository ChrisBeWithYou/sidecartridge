# brandcheck

Enforces the project rule: no brand or trademark names in anything committed to the
repository. Runs as git hooks locally and in CI.

## The rule

Nothing that goes into the repository may name a company, a game console, a handheld device,
a game, or any other commercial product or trademark. This covers code, comments,
identifiers, file names, preset and patch names, docs, assets, commit messages, and issue
and PR text. Use generic labels: sound eras ("8-bit", "16-bit FM", "16-bit sampler"), target
hardware by SoC and firmware ("H700-based handhelds"), "a hardware sampler".

Allowed:

1. Chip part numbers and chip family names used descriptively (for example YM2612, OPN2,
   OPL, 2A03, SPC700, S-DSP, H700), never paired with a console, company or product name.
2. Third-party license and copyright notices, kept unmodified.
3. Names of software dependencies and platforms needed to build, install or run the app
   (for example SDL2, CMake, PortMaster, Knulli, muOS, ROCKNIX, Linux).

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
