## What

<!-- What changes, in a sentence or two. Link the issue where this was agreed. -->

## What does not change

<!-- For engine work: which renders, prints or saved songs stay byte-identical, and how you checked. -->

## Checks

- [ ] `ctest` passes and `sidecartridge --self-test-quiet` passes
- [ ] No new warnings (MSVC `/W4`; GCC `-Wall -Wextra -Wpedantic -Wshadow`)
- [ ] `python tools/brandcheck/brandcheck.py` is clean, and this text names no commercial product
- [ ] A test covers the change

## Not verified

<!-- What you could not check: on a device, by ear, on another platform. -->
