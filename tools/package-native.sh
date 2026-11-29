#!/bin/bash
# Build the downloadable native test packages (no game data inside):
#   dist/timeflash-linux-x86_64.tar.gz   built in an ubuntu:22.04 container, libs bundled in lib/ (rpath $ORIGIN/lib), run.sh
#   dist/timeflash-windows-x64.zip       mingw-w64 cross build, fully static single .exe
# Run it locally, or on a remote build host:  tools/remote.sh 'tools/package-native.sh [linux|windows|all]'
# Needs on the host: docker (linux), mingw-w64 + curl + cmake + zip (windows). DLC code is off (RETRO_DISABLE_PLUS=ON).
# Both are built with the software renderer (RETRO_USE_HW_RENDER=OFF).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
WHAT="${1:-all}"
VERSION="$(git -C "$ROOT" describe --tags --always --dirty 2>/dev/null || date +%Y%m%d)"
DIST="$ROOT/dist"; mkdir -p "$DIST"

stage_common() { # <dir> <platform-label> <run-text>
  local d="$1"
  mkdir -p "$d/mods"
  cp "$ROOT/tools/native/settings.native.ini" "$d/settings.ini"
  cp -r "$ROOT/mod/TimeFlash" "$d/mods/TimeFlash"          # a real copy, not a symlink
  printf '[mods]\nTimeFlash=true\n' > "$d/mods/modconfig.ini"
  cp "$ROOT/engine/LICENSE.md" "$d/LICENSE.md"
  cp "$ROOT/LICENSE" "$d/LICENSE-TimeFlash.txt"
  cp "$ROOT/THIRD-PARTY-NOTICES.txt" "$d/THIRD-PARTY-NOTICES.txt"
  sed -e "s/@@PLATFORM@@/$2/" -e "s/@@VERSION@@/$VERSION/" -e "/@@RUN@@/{r $3" -e "d}" "$ROOT/tools/native/README.txt" > "$d/README.txt"
}

if [ "$WHAT" = all ] || [ "$WHAT" = linux ]; then
  S="$DIST/stage/timeflash-linux-x86_64"; rm -rf "$S"; mkdir -p "$S"
  docker run --rm -v "$ROOT:/src:ro" -v "$DIST/stage:/out" ubuntu:22.04 \
    bash /src/tools/native/linux-build-in-container.sh /src /out/timeflash-linux-x86_64
  # the container runs as root: hand the staged files back to the invoking user (non-root CI runners)
  docker run --rm -v "$DIST/stage:/out" ubuntu:22.04 chown -R "$(id -u):$(id -g)" /out
  cat > "$S/run.sh" <<'EOS'
#!/bin/sh
# Starts the game from this folder (so Data.rsdk, settings.ini and mods/ are found) using the bundled libs in lib/.
cd "$(dirname "$(readlink -f "$0")")" || exit 1
if [ ! -f Data.rsdk ]; then echo "Data.rsdk not found: copy your own Sonic CD (2011) Data.rsdk into $(pwd)"; exit 1; fi
exec ./RSDKv3 "$@"
EOS
  chmod +x "$S/run.sh" "$S/RSDKv3"
  printf '2. Start it with ./run.sh (or run ./RSDKv3 from this folder). Needs a desktop with X11 or Wayland(XWayland),\n   glibc 2.35+ (Ubuntu 22.04, Debian 12, Fedora, Arch...). SDL2 and the codec libs are bundled in lib/.\n' > "$DIST/run-linux.txt"
  stage_common "$S" "Linux x86_64" "$DIST/run-linux.txt"
  rm -f "$DIST/timeflash-linux-x86_64.tar.gz"
  tar -C "$DIST/stage" --owner=0 --group=0 -czf "$DIST/timeflash-linux-x86_64.tar.gz" timeflash-linux-x86_64
  echo "OK: $DIST/timeflash-linux-x86_64.tar.gz ($(du -h "$DIST/timeflash-linux-x86_64.tar.gz" | cut -f1))"
fi

if [ "$WHAT" = all ] || [ "$WHAT" = windows ]; then
  PFX="$HOME/.cache/tf-mingw/prefix"
  "$ROOT/tools/native/windows-deps.sh" "$PFX"
  B="$ROOT/engine/build-win"; rm -rf "$B"
  cmake -S "$ROOT/engine" -B "$B" -DCMAKE_TOOLCHAIN_FILE="$ROOT/engine/platforms/mingw-w64.cmake" -DPLATFORM=MinGW \
    -DCMAKE_BUILD_TYPE=Release -DRETRO_USE_HW_RENDER=OFF -DRETRO_DISABLE_PLUS=ON -DTF_MINGW_PREFIX="$PFX" >/dev/null
  cmake --build "$B" -j"$(nproc)"
  S="$DIST/stage/timeflash-windows-x64"; rm -rf "$S"; mkdir -p "$S"
  x86_64-w64-mingw32-strip -o "$S/RSDKv3.exe" "$B/RSDKv3.exe"
  printf '2. Double-click RSDKv3.exe. It is a single static 64-bit .exe, no installer or extra DLLs.\n   (Windows 10/11. SmartScreen may warn about an unsigned program: More info > Run anyway.)\n' > "$DIST/run-windows.txt"
  stage_common "$S" "Windows x64" "$DIST/run-windows.txt"
  sed -i 's/$/\r/' "$S/README.txt"
  rm -f "$DIST/timeflash-windows-x64.zip"
  (cd "$DIST/stage" && zip -qr "$DIST/timeflash-windows-x64.zip" timeflash-windows-x64)
  echo "OK: $DIST/timeflash-windows-x64.zip ($(du -h "$DIST/timeflash-windows-x64.zip" | cut -f1))"
fi
