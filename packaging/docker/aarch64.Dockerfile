# Cross build image for the handheld binary: aarch64 Linux, glibc 2.31.
#
# Debian bullseye is used for its old glibc, so the binary runs on current and
# older handheld firmwares. SDL2 headers come from bullseye's libsdl2-dev (2.0.14),
# which also keeps the code to SDL2 API that every firmware's newer SDL2 has.
# The binary links dynamically against libSDL2-2.0.so.0; nothing from SDL2 is
# bundled. CMake from bullseye is too old (3.18), so a pinned CMake comes from pip.
#
# Bullseye's long-term support ended in 2026 and its packages are leaving the live
# mirrors, so apt reads a fixed snapshot of the archive. This also makes the image
# reproducible. Change SNAPSHOT to move to newer package versions.
FROM debian:bullseye

ARG SNAPSHOT=20260824T000000Z
ENV DEBIAN_FRONTEND=noninteractive
RUN rm -f /etc/apt/sources.list.d/* \
 && printf '%s\n' \
      "deb http://snapshot.debian.org/archive/debian/${SNAPSHOT} bullseye main" \
      "deb http://snapshot.debian.org/archive/debian/${SNAPSHOT} bullseye-updates main" \
      "deb http://snapshot.debian.org/archive/debian-security/${SNAPSHOT} bullseye-security main" \
      > /etc/apt/sources.list \
 && echo 'Acquire::Check-Valid-Until "false";' > /etc/apt/apt.conf.d/99snapshot \
 && echo 'Acquire::Retries "5";' >> /etc/apt/apt.conf.d/99snapshot \
 && dpkg --add-architecture arm64 \
 && apt-get update \
 && apt-get install -y --no-install-recommends \
      crossbuild-essential-arm64 libsdl2-dev:arm64 pkg-config \
      ninja-build python3 python3-pip qemu-user-static file zip shellcheck ca-certificates \
 && pip3 install --no-cache-dir cmake==3.31.6 \
 && rm -rf /var/lib/apt/lists/*

WORKDIR /src
