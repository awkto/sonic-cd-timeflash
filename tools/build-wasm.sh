#!/bin/bash
# Build the WebAssembly (Emscripten) version of the engine + TimeFlash mod into dist/web/ (no game data inside).
# Run it locally, or on a remote build host:  tools/remote.sh 'tools/build-wasm.sh'
#   bundled build (local use only):   tools/remote.sh 'tools/build-wasm.sh --bundle game/Data.rsdk'
#
# Output (plain static files, any nginx will do):
#   dist/web/                 index.html, config.js, RSDKv3.js/.wasm/.data   (bring-your-own-Data.rsdk page)
#   dist/web-bundled/         the same + Data.rsdk next to it, config.js says "bundled"
#   dist/timeflash-web*.tar.gz
# Env: EMSDK_VERSION (default 3.1.74), EMSDK_DIR (default ~/emsdk), WEB_PLUS=1 to keep the Plus DLC code
#      (default: RETRO_DISABLE_PLUS=ON as for any public build).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
EMSDK_VERSION="${EMSDK_VERSION:-3.1.74}"
EMSDK_DIR="${EMSDK_DIR:-$HOME/emsdk}"
BUNDLE=""
[ "${1:-}" = "--bundle" ] && BUNDLE="$(realpath "$2")"

# Already have a matching emcc on PATH (GitHub Actions: mymindstorm/setup-emsdk)? Use it. Otherwise install emsdk on demand.
if command -v emcc >/dev/null && emcc --version 2>/dev/null | head -1 | grep -q "$EMSDK_VERSION"; then
  echo "Using emcc from PATH ($EMSDK_VERSION)"
else
  if [ ! -x "$EMSDK_DIR/emsdk" ]; then
    command -v git >/dev/null && command -v python3 >/dev/null && command -v cmake >/dev/null && command -v make >/dev/null \
      || DEBIAN_FRONTEND=noninteractive apt-get install -y -q git python3 cmake make xz-utils
    git clone --depth 1 https://github.com/emscripten-core/emsdk.git "$EMSDK_DIR"
  fi
  if [ ! -d "$EMSDK_DIR/upstream/emscripten" ] || ! grep -q "\"$EMSDK_VERSION\"" "$EMSDK_DIR/.emscripten_installed_version" 2>/dev/null; then
    "$EMSDK_DIR/emsdk" install "$EMSDK_VERSION"
    "$EMSDK_DIR/emsdk" activate "$EMSDK_VERSION"
    echo "\"$EMSDK_VERSION\"" > "$EMSDK_DIR/.emscripten_installed_version"
  fi
  # shellcheck disable=SC1091
  source "$EMSDK_DIR/emsdk_env.sh" >/dev/null
fi

# Files preloaded into the virtual FS at /game: settings.ini + mods/TimeFlash + modconfig (the mod is always bundled)
STAGE="$ROOT/engine/build-wasm/stage"
rm -rf "$STAGE"; mkdir -p "$STAGE/mods"
cp "$ROOT/web/settings.web.ini" "$STAGE/settings.ini"
cp -r "$ROOT/mod/TimeFlash" "$STAGE/mods/TimeFlash"
printf '[mods]\nTimeFlash=true\n' > "$STAGE/mods/modconfig.ini"

DISABLE_PLUS=ON; [ "${WEB_PLUS:-0}" = 1 ] && DISABLE_PLUS=OFF
emcmake cmake -S "$ROOT/engine" -B "$ROOT/engine/build-wasm" -DCMAKE_BUILD_TYPE=Release \
  -DRETRO_USE_HW_RENDER=OFF -DRETRO_DISABLE_PLUS=$DISABLE_PLUS -DTF_WEB_PRELOAD="$STAGE" >/dev/null
cmake --build "$ROOT/engine/build-wasm" -j"$(nproc)"

OUT="$ROOT/dist/web"
rm -rf "$OUT"; mkdir -p "$OUT"
cp "$ROOT"/engine/build-wasm/RSDKv3.{js,wasm,data} "$OUT/"
cp "$ROOT/web/index.html" "$ROOT/web/map.html" "$ROOT/web/tfmap.js" "$ROOT/web/tfrec.js" "$ROOT/web/object-groups.json" "$OUT/"
cp "$ROOT/engine/LICENSE.md" "$OUT/LICENSE.md"
cp "$ROOT/THIRD-PARTY-NOTICES.txt" "$OUT/THIRD-PARTY-NOTICES.txt"
touch "$OUT/.nojekyll"
# the version shown on the page: the tag (or tag-N-gSHA), else the Android versionName
VER="${TF_VERSION:-$(git -C "$ROOT" describe --tags --always 2>/dev/null || true)}"
[ -n "$VER" ] || VER="v$(sed -n "s/.*versionName *[\"']\([^\"']*\)[\"'].*/\1/p" "$ROOT/android/app/build.gradle" | head -1)"
echo "window.TF_CONFIG = { bundled: false, version: \"${VER}\" };" > "$OUT/config.js"
tar -C "$ROOT/dist" -czf "$ROOT/dist/timeflash-web.tar.gz" web
echo "OK: $OUT ($(du -sh "$OUT" | cut -f1))"

if [ -n "$BUNDLE" ]; then
  B="$ROOT/dist/web-bundled"
  rm -rf "$B"; cp -r "$OUT" "$B"
  cp "$BUNDLE" "$B/Data.rsdk"
  sed -i 's/bundled: false/bundled: true, dataUrl: "Data.rsdk"/' "$B/config.js"
  tar -C "$ROOT/dist" -czf "$ROOT/dist/timeflash-web-bundled.tar.gz" web-bundled
  echo "OK: $B ($(du -sh "$B" | cut -f1))"
fi
