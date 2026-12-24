#!/usr/bin/env bash
# Builds the aarch64 handheld binary in Docker and packages the PortMaster port.
# Runs from Git Bash on Windows or from a Linux/macOS shell; needs Docker.
#
#   bash packaging/build-port.sh
#
# Output: build/sidecartridge.zip (install zip) and build/port/sidecartridge/
# (the folder layout PortMaster's repository expects).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
IMAGE="sidecartridge-aarch64-build:bullseye"

docker build -t "$IMAGE" -f "$ROOT/packaging/docker/aarch64.Dockerfile" "$ROOT/packaging/docker"

SRC="$ROOT"
OWNER=(-e HOST_UID="$(id -u)" -e HOST_GID="$(id -g)")   # give build/ back to the user on Linux
case "$(uname -s)" in
  MINGW*|MSYS*|CYGWIN*)
    SRC="$(cd "$ROOT" && pwd -W)"   # Windows path for Docker Desktop
    export MSYS_NO_PATHCONV=1       # stop Git Bash rewriting /src
    OWNER=()
    ;;
esac

docker run --rm -v "$SRC:/src" -w /src "${OWNER[@]}" \
  "$IMAGE" bash packaging/docker/build-aarch64.sh
