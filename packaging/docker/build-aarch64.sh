#!/bin/bash
# Runs inside the packaging/docker image with the source tree mounted at /src.
# Cross-builds the aarch64 binary, runs the tests under qemu, checks the ELF and
# assembles the PortMaster port folder and install zip in build/.
set -euo pipefail
cd /src

B=build/aarch64
PORT_SRC=packaging/portmaster/sidecartridge
STAGE=build/port          # repository layout (what goes into a PortMaster-New PR)
ZIPSTAGE=build/zipstage   # install layout (what PortMaster or autoinstall unpacks)
ZIP=build/sidecartridge.zip

echo "== configure"
cmake -S . -B "$B" -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE=packaging/toolchains/aarch64-linux-gnu.cmake -DSC_WERROR=ON
echo "== build"
cmake --build "$B"
echo "== tests (aarch64 binaries under qemu user emulation)"
# In parallel: each test is its own emulated process, and one after the other they take most of an hour.
ctest --test-dir "$B" --output-on-failure -j "$(nproc)"

BIN="$B/platform/sidecartridge"
echo "== ELF checks"
file "$BIN"
aarch64-linux-gnu-readelf -d "$BIN" | grep NEEDED
NEED_GLIBC=$(aarch64-linux-gnu-objdump -T "$BIN" | grep -o 'GLIBC_[0-9.]*' | sort -uV | tail -1 | sed 's/GLIBC_//')
echo "highest glibc symbol version required: $NEED_GLIBC"
if aarch64-linux-gnu-objdump -T "$BIN" | grep -q 'SDL_'; then
  echo "SDL2 is linked dynamically"
fi
PORT_GLIBC=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["attr"]["min_glibc"])' "$PORT_SRC/port.json")
if [ "$PORT_GLIBC" != "$NEED_GLIBC" ]; then
  echo "ERROR: port.json min_glibc is '$PORT_GLIBC' but the binary needs $NEED_GLIBC" >&2
  exit 1
fi

echo "== smoke run under qemu (dummy video, disk audio)"
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=disk SDL_DISKAUDIOFILE=/dev/null \
  qemu-aarch64-static -L /usr/aarch64-linux-gnu "$BIN" --self-test-quiet --self-test-seconds 2 --cell 16 \
  || echo "WARNING: smoke run failed (emulation only, not a device result)"

echo "== launch script checks"
shellcheck -S error "$PORT_SRC/Sidecartridge.sh"
if grep -rlI $'\r' "$PORT_SRC"; then echo "ERROR: CRLF line endings found" >&2; exit 1; fi

echo "== assemble port folder ($STAGE)"
rm -rf "$STAGE" "$ZIPSTAGE" "$ZIP"
mkdir -p "$STAGE"
cp -r "$PORT_SRC" "$STAGE/"
P="$STAGE/sidecartridge"
cp "$BIN" "$P/sidecartridge/sidecartridge.aarch64"
if [ -f LICENSE ]; then
  cp LICENSE "$P/sidecartridge/licenses/LICENSE.sidecartridge.txt"
else
  echo "WARNING: no LICENSE file at the repository root; PortMaster requires the project's licence" >&2
fi
cp third_party/samples/CREDITS.md "$P/sidecartridge/licenses/CREDITS.samples.md" # the recordings in the program
if [ ! -f "$P/screenshot.png" ] && [ ! -f "$P/screenshot.jpg" ]; then
  echo "WARNING: no screenshot; PortMaster requires a real 640x480 device capture under 100 KB" >&2
fi
if [ -n "$(find "$P" -type l)" ]; then echo "ERROR: symlinks in the port" >&2; exit 1; fi

echo "== assemble install zip ($ZIP)"
mkdir -p "$ZIPSTAGE"
cp "$P/Sidecartridge.sh" "$ZIPSTAGE/"
cp -r "$P/sidecartridge" "$ZIPSTAGE/"
cp "$P/port.json" "$P/gameinfo.xml" "$ZIPSTAGE/sidecartridge/"
cp "$P/README.md" "$ZIPSTAGE/sidecartridge/sidecartridge.md"
for s in screenshot.png screenshot.jpg cover.png cover.jpg; do
  if [ -f "$P/$s" ]; then cp "$P/$s" "$ZIPSTAGE/sidecartridge/"; fi
done
chmod 755 "$ZIPSTAGE/Sidecartridge.sh" "$ZIPSTAGE/sidecartridge/sidecartridge.aarch64"
(cd "$ZIPSTAGE" && zip -r -X "../$(basename "$ZIP")" Sidecartridge.sh sidecartridge >/dev/null)
python3 -m zipfile -l "$ZIP"

if [ -n "${HOST_UID:-}" ]; then chown -R "$HOST_UID:${HOST_GID:-$HOST_UID}" build; fi
echo "== done: $ZIP"
