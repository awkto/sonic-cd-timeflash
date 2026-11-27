#!/bin/bash
# Runs INSIDE an ubuntu:22.04 container (see tools/package-native.sh). Builds the Linux engine and stages the libs.
# usage: linux-build-in-container.sh <repo-root> <outdir>
set -euo pipefail
ROOT="$1"; OUT="$2"
export DEBIAN_FRONTEND=noninteractive
apt-get update -q
apt-get install -y -q build-essential cmake pkg-config curl ca-certificates libogg-dev libvorbis-dev libtheora-dev \
  libx11-dev libxext-dev libxcursor-dev libxi-dev libxrandr-dev libxfixes-dev libxss-dev libxinerama-dev libxxf86vm-dev \
  libxkbcommon-dev libwayland-dev wayland-protocols libasound2-dev libpulse-dev libdrm-dev libgbm-dev libgl-dev libegl-dev \
  libudev-dev libdbus-1-dev
# SDL2 from source (not the distro package): its X11/Wayland/audio backends are dlopen'd at runtime, so the bundled
# libSDL2 has no hard dependency on libdecor/libpulse/libwayland/... and works on any desktop distro.
curl -fsSL -o /tmp/sdl2.tgz https://github.com/libsdl-org/SDL/releases/download/release-2.30.9/SDL2-2.30.9.tar.gz
mkdir /tmp/sdl2 && tar -xzf /tmp/sdl2.tgz -C /tmp/sdl2 --strip-components=1
( cd /tmp/sdl2 && ./configure --prefix=/opt/sdl2 --disable-static >/dev/null && make -j"$(nproc)" >/dev/null && make install >/dev/null )
# libtheora from source too: Ubuntu's libtheoradec hard-depends on libcairo, which not every desktop has
curl -fsSL -o /tmp/theora.tgz https://downloads.xiph.org/releases/theora/libtheora-1.1.1.tar.gz
mkdir /tmp/theora && tar -xzf /tmp/theora.tgz -C /tmp/theora --strip-components=1
( cd /tmp/theora && ./configure --prefix=/opt/sdl2 --disable-static --disable-examples --disable-encode --disable-doc --disable-spec \
    --disable-sdltest --disable-vorbistest >/dev/null && make -j"$(nproc)" >/dev/null && make install >/dev/null )
export PKG_CONFIG_PATH=/opt/sdl2/lib/pkgconfig
BUILD=/tmp/build-linux
cmake -S "$ROOT/engine" -B $BUILD -DCMAKE_BUILD_TYPE=Release -DRETRO_USE_HW_RENDER=OFF -DRETRO_DISABLE_PLUS=ON \
  -DCMAKE_EXE_LINKER_FLAGS=-L/opt/sdl2/lib -DCMAKE_BUILD_RPATH_USE_ORIGIN=ON -DCMAKE_BUILD_WITH_INSTALL_RPATH=ON -DCMAKE_INSTALL_RPATH='$ORIGIN/lib' >/dev/null
cmake --build $BUILD -j"$(nproc)"
mkdir -p "$OUT/lib"
cp $BUILD/RSDKv3 "$OUT/RSDKv3"
# bundle the non-system libraries (everything else comes from the host: glibc, libstdc++, X11/audio dlopen'd by SDL2)
LD_LIBRARY_PATH=/opt/sdl2/lib ldd "$OUT/RSDKv3" | tee /dev/stderr | awk '/=> \//{print $3}' | grep -E '/lib(SDL2|ogg|vorbis|vorbisfile|theora|theoradec)[-.]' | while read -r l; do
  [ "$(readlink -f "$l")" = "$(readlink -f "$OUT/lib/$(basename "$l")")" ] || cp -L "$l" "$OUT/lib/$(basename "$l")"
done
ls -la "$OUT/lib"
chmod -R a+rX "$OUT"
