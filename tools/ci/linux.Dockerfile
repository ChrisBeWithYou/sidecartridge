# The hosted Linux job's system, for tools/ci/linux-local.sh: the release that "ubuntu-latest" in
# .github/workflows/build.yml stands for, its compiler, and what else the runner's image already holds.
# When the job's log says another release or compiler, change it here.
FROM ubuntu:26.04
RUN apt-get update \
  && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
       build-essential cmake git python3 ninja-build libsdl2-dev \
  && rm -rf /var/lib/apt/lists/*
