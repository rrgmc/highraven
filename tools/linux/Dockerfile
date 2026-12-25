# The Linux build of High Raven, on Debian 13 with the pinned Qt: the compiler and the libraries
# only. The sources are mounted when it runs, and check.sh builds and tests them. It is for the
# computer's own processor, so ARM64 on a Mac with Apple silicon: an emulated x86-64 is slow, and the
# thread sanitizer does not start there. The archives are always for x86-64 (packaging/linux).
#   docker build -t highraven-dev -f tools/linux/Dockerfile .
#   docker run --rm -v <repository>:/src:ro -v highraven-dev-ccache:/ccache \
#       highraven-dev linux linux-asan
# The thread sanitizer's preset, linux-tsan, needs two options more (check.sh says why):
#       --security-opt seccomp=unconfined -v highraven-dev-qt-tsan:/opt/qt-tsan
# `task linux` does all of it.
FROM debian:trixie-slim

# The second group is what Qt Gui and Widgets need to build and to start on the offscreen platform;
# the headless programs do without it. The last line is for building Qt itself (build-qt-tsan.sh).
RUN apt-get update && apt-get install -y --no-install-recommends \
        binutils ca-certificates ccache cmake g++ libbrotli1 libglib2.0-0t64 libgssapi-krb5-2 \
        libssl-dev ninja-build python3-venv zlib1g-dev \
        libdbus-1-3 libegl-dev libfontconfig1 libfreetype6 libgl-dev libopengl-dev libxkbcommon-dev \
        fonts-dejavu-core \
        libfontconfig-dev libfreetype-dev libicu-dev perl \
    && rm -rf /var/lib/apt/lists/*

COPY --from=ghcr.io/astral-sh/uv:0.12.15@sha256:62f8c047d0a0e9ece6b53fc63df902585a67a47a7f318ddec4a37db586edc8e3 \
    /uv /uvx /usr/local/bin/

ENV QT_ROOT=/opt/qt LANG=C.UTF-8 CCACHE_DIR=/ccache
COPY scripts/setup.sh scripts/setup.qt.py scripts/setup.qt.py.lock /opt/highraven/scripts/
RUN sh /opt/highraven/scripts/setup.sh && rm -rf /root/.cache/uv

# Not root: the tests of owner-only files mean nothing to a user who may read everything.
RUN useradd -m dev && mkdir /work /ccache /opt/qt-tsan && chown dev:dev /work /ccache /opt/qt-tsan
USER dev
WORKDIR /work
ENTRYPOINT ["sh", "/src/tools/linux/check.sh"]
