#!/bin/bash
# Cross-builds static SDL2 + libogg + libvorbis + libtheora (decoder only) for mingw-w64 into a prefix.
# usage: windows-deps.sh <prefix>   (sources are cached in ~/.cache/tf-mingw)
set -euo pipefail
PREFIX="$(realpath -m "$1")"; mkdir -p "$PREFIX"
[ -f "$PREFIX/.done" ] && { echo "deps already built in $PREFIX"; exit 0; }
HOST=x86_64-w64-mingw32
C="$HOME/.cache/tf-mingw"; mkdir -p "$C"; cd "$C"
fetch() { [ -f "$2" ] || curl -fsSL -o "$2" "$1"; }
fetch https://github.com/libsdl-org/SDL/releases/download/release-2.30.9/SDL2-2.30.9.tar.gz sdl2.tgz
fetch https://downloads.xiph.org/releases/ogg/libogg-1.3.5.tar.gz ogg.tgz
fetch https://downloads.xiph.org/releases/vorbis/libvorbis-1.3.7.tar.gz vorbis.tgz
fetch https://downloads.xiph.org/releases/theora/libtheora-1.1.1.tar.gz theora.tgz
export PKG_CONFIG_PATH="$PREFIX/lib/pkgconfig" PKG_CONFIG_LIBDIR="$PREFIX/lib/pkgconfig"
export CC=$HOST-gcc-posix CXX=$HOST-g++-posix
J="$(nproc)"
build() { # name tarball configure-args...
  local n="$1" t="$2"; shift 2
  rm -rf "src-$n"; mkdir "src-$n"; tar -xzf "$t" -C "src-$n" --strip-components=1
  ( cd "src-$n" && ./configure --host=$HOST --prefix="$PREFIX" --disable-shared --enable-static "$@" >/dev/null && make -j"$J" >/dev/null && make install >/dev/null )
}
build ogg ogg.tgz
build vorbis vorbis.tgz --disable-examples --disable-docs
build theora theora.tgz --disable-examples --disable-encode --disable-doc --disable-spec --disable-vorbistest --disable-sdltest --disable-asm --with-ogg="$PREFIX" --with-vorbis="$PREFIX"
build sdl2 sdl2.tgz
touch "$PREFIX/.done"
echo "deps built in $PREFIX"
