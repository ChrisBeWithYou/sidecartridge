# Contributing

sidecartridge is early and its design is still moving. Reports and ideas are welcome now.
Code is welcome by arrangement: small fixes directly, anything larger after a word in an
issue first.

## Reporting a problem

Use the **Problem report** form under Issues. A report is most useful when it says:

- What you did, step by step, and what you expected.
- What you heard or saw instead. For sound, say which chip and style the band had, the tempo,
  and whether it happens every time.
- Where it ran: the desktop build, or a handheld. For a handheld give its chip (for example
  H700), the firmware and its version, and how the sound left the device (speaker, headphones,
  USB audio).
- The log. [docs/device-testing.md](docs/device-testing.md) says where the app writes it on a
  handheld. On a desktop it is what the program prints in the terminal it was started from.
- The song file, if the problem is with one song.

Please do not name commercial products in a report. Say "an H700-based handheld" or "my
sampler". The reason is under [The naming rule](#the-naming-rule).

## Suggesting something

Use the **Idea** form. Every feature is held to one test: does it help make something worth
sampling within a minute? The README lists [what the app will not do](README.md#what-it-will-not-do),
on purpose: no timeline, no song arranger, no mixing tools and no drum programming.

## Changing the code

Small fixes can come as a pull request straight away. For a new feature, a new sound, a new
style or a change to how something is played, open an issue first and wait for an answer. A
large pull request that arrives without one is likely to be declined, however good it is.

Some parts cannot be changed from outside yet. The band's patterns, the instrument banks and
the style sounds are generated files, and the data they are made from is not in the
repository. Do not edit generated files by hand; say in an issue what you would change.

[docs/build.md](docs/build.md) has the build for each platform. Before you open a pull request:

- **Run the tests.** `ctest` must pass, and so must the app's own check,
  `sidecartridge --self-test-quiet`.
- **No warnings.** The code is kept clean under MSVC `/W4` and under GCC with
  `-Wall -Wextra -Wpedantic -Wshadow`. The checks that run on a pull request build for Linux and
  for the handheld with warnings as errors. A build of your own does not, unless you add
  `-DSC_WERROR=ON` when you configure it.
- **Run the brand check.** `python tools/brandcheck/brandcheck.py`, or set the hooks once with
  `git config core.hooksPath .githooks` and it runs on every commit.
- **Add a test** for what you changed. Tests are plain C programs in `tests/` and
  `platform/tests/`.

The engine has rules that a change must keep:

- `core/` makes no SDL or operating system calls, does no file I/O and never allocates. The
  caller owns all memory.
- The audio thread never allocates, takes a lock or touches a file.
- Output is deterministic. The same song and take give the same samples on every run and every
  platform, and a loop repeats exactly. There is no random state; choices are computed from the
  take and the position in the loop.
- An effect that is switched off leaves the output sample-identical, and an effect that is on
  is in every print.

## The naming rule

Nothing in this repository names a company, a game console, a handheld device, a game or any
other commercial product. That covers code, comments, file names, patch names, documents,
commit messages, and the text of issues and pull requests.
[tools/brandcheck](tools/brandcheck/README.md) has the rule in full, what is allowed (chip part
numbers, the software needed to build and run the app, licence notices) and the check that
enforces it.

## Sounds and samples

A recording may be bundled only if its own source puts it in the public domain or under a
Creative Commons Attribution licence. Nothing non-commercial, share-alike or of unknown origin
is accepted, even when it would probably be fine.
[third_party/samples](third_party/samples/README.md) has the rule in full and the record that
every sample needs.

## Licence

The project is under the [MIT License](LICENSE). By sending a change you agree that it is
yours to give and that it is released under the same licence.
