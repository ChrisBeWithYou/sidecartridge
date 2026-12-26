#!/usr/bin/env bash
# The Linux job of .github/workflows/build.yml in a container, to run before pushing: the same system,
# compiler, steps and -Werror. Runs from Git Bash on Windows or from a Linux/macOS shell; needs Docker.
#
#   bash tools/ci/linux-local.sh                 configure, build, test, self-test
#   bash tools/ci/linux-local.sh --keep-going    show the errors of every file, not only the first
#   bash tools/ci/linux-local.sh --jobs 4        tests side by side (the job runs one at a time)
#
# It builds the files as they are in the working tree, copied into the container; nothing is written here.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
IMAGE="sidecartridge-linux-ci:26.04"
KEEP=1
JOBS=1
while [ $# -gt 0 ]; do
  case "$1" in
    --keep-going) KEEP=0 ;;
    --jobs) JOBS="${2:?--jobs needs a number}"; shift ;;
    *) echo "unknown option $1" >&2; exit 2 ;;
  esac
  shift
done

SRC="$ROOT"
DOCKERFILES="$ROOT/tools/ci"
case "$(uname -s)" in
  MINGW*|MSYS*|CYGWIN*)
    SRC="$(cd "$ROOT" && pwd -W)"   # Windows path for Docker Desktop
    DOCKERFILES="$SRC/tools/ci"
    export MSYS_NO_PATHCONV=1       # stop Git Bash rewriting /src
    ;;
esac

docker build -q -t "$IMAGE" -f "$DOCKERFILES/linux.Dockerfile" "$DOCKERFILES"

docker run --rm -v "$SRC:/src:ro" -e KEEP="$KEEP" -e JOBS="$JOBS" "$IMAGE" bash -euo pipefail -c '
  mkdir /work && cd /src
  tar --exclude=./.git --exclude=./build --exclude="./build-*" --exclude=./docs/private --exclude=./.claude -cf - . | tar -xf - -C /work
  cd /work
  cc --version | head -1
  cmake -S . -B build/linux -G Ninja -DCMAKE_BUILD_TYPE=Release -DSC_WERROR=ON
  cmake --build build/linux -- -k "$KEEP"
  ctest --test-dir build/linux --output-on-failure -j "$JOBS"
  # as in the job, a failure of this one is shown and does not count
  SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=disk SDL_DISKAUDIOFILE=build/linux/self-test.raw \
    build/linux/platform/sidecartridge --self-test-quiet || echo "WARNING: the self-test failed"
'
