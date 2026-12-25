# Where the archives for Linux are built: AlmaLinux 9, which has the glibc (2.34) that
# the prebuilt Qt asks for, and no newer one. A program does not start where glibc is older than
# where it was built. Its gcc 14 keeps to the old libstdc++ too. `task linux-package` uses it, with
# the whole repository mounted at /src (package.sh).
FROM --platform=linux/amd64 almalinux:9

# As in tools/linux/Dockerfile: the second group is what Qt Gui and Widgets need, as the tests of
# the windows run here too. The third is what the plugins of the desktop load, some of which goes into
# its archive. The last one is there for its license: the ICU itself comes with Qt.
RUN dnf install -y --setopt=install_weak_deps=False epel-release dnf-plugins-core \
    && dnf config-manager --set-enabled crb \
    && dnf install -y --setopt=install_weak_deps=False \
        ccache cmake gcc-toolset-14-gcc-c++ ninja-build openssl-devel python3-pip \
        brotli glib2 krb5-libs libzstd zlib \
        dbus-libs dejavu-sans-fonts fontconfig freetype libglvnd-devel libxkbcommon-devel \
        gtk3 libX11-xcb libwayland-client libwayland-cursor libwayland-egl libxkbcommon-x11 \
        xcb-util xcb-util-cursor xcb-util-image xcb-util-keysyms xcb-util-renderutil xcb-util-wm \
        libicu \
    && dnf clean all
ENV PATH=/opt/rh/gcc-toolset-14/root/usr/bin:/usr/local/bin:/usr/bin:/usr/sbin

COPY --from=ghcr.io/astral-sh/uv:0.12.15@sha256:62f8c047d0a0e9ece6b53fc63df902585a67a47a7f318ddec4a37db586edc8e3 \
    /uv /uvx /usr/local/bin/

ENV QT_ROOT=/opt/qt LANG=C.UTF-8 CCACHE_DIR=/ccache
COPY scripts/setup.sh scripts/setup.qt.py scripts/setup.qt.py.lock /opt/highraven/scripts/
RUN sh /opt/highraven/scripts/setup.sh && rm -rf /root/.cache/uv

# Not root, as in tools/linux/Dockerfile.
RUN useradd -m dev && mkdir /work /ccache /out && chown dev:dev /work /ccache /out
USER dev
WORKDIR /work
ENTRYPOINT ["sh", "/src/packaging/linux/package.sh"]
