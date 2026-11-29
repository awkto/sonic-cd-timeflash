#!/bin/bash
# Build the Android APK of TimeFlash (issue #24): SDL2 + RSDKv3 (software renderer) + the TimeFlash mod, no game data.
# Meant for a build droplet (fresh Ubuntu 24.04 is fine), not the user's main machine:
#   tools/build-android.sh --setup          # once: JDK 17, Android cmdline-tools, SDK 34, build-tools, NDK 26.3, cmake
#   TF_KEYSTORE=~/timeflash-release.jks TF_KEYSTORE_PASS=... tools/build-android.sh
#   (on pro: TF_KEYSTORE_PASS="$(bao kv get -field=store_password kv/sonic-cd-timeflash-android)")
#
# Output: dist/timeflash-android-<version>.apk (arm64-v8a + x86_64, signed with the release key when TF_KEYSTORE is set,
# otherwise with the debug key). Env: ANDROID_HOME (default /opt/android-sdk), ABIS (default "arm64-v8a;x86_64"),
# SDL_VERSION (2.28.5), TF_KEY_ALIAS (timeflash), TF_KEY_PASS (= TF_KEYSTORE_PASS).
#
# Fetched (not committed) on the first run:
#   engine/dependencies/android/{SDL,libogg,libvorbis,libtheora}   sources (SDL 2.28.5, ogg 1.3.5, vorbis 1.3.7, theora 1.1.1)
#   android/app/src/main/java/org/libsdl/app/                      SDL's Java glue from the same SDL release (unmodified)
#   android/app/src/main/assets/game/                              settings.ini (Android values) + mods/TimeFlash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
export ANDROID_HOME="${ANDROID_HOME:-/opt/android-sdk}"
export ANDROID_SDK_ROOT="$ANDROID_HOME"
NDK_VERSION=26.3.11579264
SDL_VERSION="${SDL_VERSION:-2.28.5}"
ABIS="${ABIS:-arm64-v8a;x86_64}"

if [ "${1:-}" = "--setup" ]; then
  export DEBIAN_FRONTEND=noninteractive
  apt-get update -q
  apt-get install -y -q openjdk-17-jdk-headless unzip curl git rsync python3
  mkdir -p "$ANDROID_HOME/cmdline-tools"
  if [ ! -x "$ANDROID_HOME/cmdline-tools/latest/bin/sdkmanager" ]; then
    T=$(mktemp -d)
    curl -sSLo "$T/clt.zip" https://dl.google.com/android/repository/commandlinetools-linux-11076708_latest.zip
    unzip -q "$T/clt.zip" -d "$T" && mv "$T/cmdline-tools" "$ANDROID_HOME/cmdline-tools/latest" && rm -rf "$T"
  fi
  SM="$ANDROID_HOME/cmdline-tools/latest/bin/sdkmanager"
  yes | "$SM" --licenses >/dev/null || true
  "$SM" "platform-tools" "platforms;android-34" "build-tools;34.0.0" "ndk;$NDK_VERSION" "cmake;3.22.1"
  # for tests in the emulator (needs /dev/kvm): "$SM" emulator "system-images;android-34;google_apis;x86_64"
  echo "OK: Android SDK in $ANDROID_HOME"
  exit 0
fi

DEPS="$ROOT/engine/dependencies/android"
mkdir -p "$DEPS"
fetch() { # url dir-name-in-tarball target
  local url=$1 inner=$2 target=$3
  [ -d "$target" ] && return 0
  local t; t=$(mktemp -d)
  echo "fetch $url"
  curl -sSLf "$url" -o "$t/src.tgz"
  tar -xzf "$t/src.tgz" -C "$t"
  mv "$t/$inner" "$target"
  rm -rf "$t"
}
fetch "https://github.com/libsdl-org/SDL/releases/download/release-$SDL_VERSION/SDL2-$SDL_VERSION.tar.gz" "SDL2-$SDL_VERSION" "$DEPS/SDL"
fetch https://downloads.xiph.org/releases/ogg/libogg-1.3.5.tar.gz libogg-1.3.5 "$DEPS/libogg"
fetch https://downloads.xiph.org/releases/vorbis/libvorbis-1.3.7.tar.gz libvorbis-1.3.7 "$DEPS/libvorbis"
fetch https://downloads.xiph.org/releases/theora/libtheora-1.1.1.tar.gz libtheora-1.1.1 "$DEPS/libtheora"
# libogg's configure normally generates this (same file as upstream RSDKv3 dependencies/android/config_types.h)
cat > "$DEPS/libogg/include/ogg/config_types.h" <<'EOF'
#ifndef __CONFIG_TYPES_H__
#define __CONFIG_TYPES_H__
#include <stdint.h>
typedef int16_t ogg_int16_t;
typedef uint16_t ogg_uint16_t;
typedef int32_t ogg_int32_t;
typedef uint32_t ogg_uint32_t;
typedef int64_t ogg_int64_t;
typedef uint64_t ogg_uint64_t;
#endif
EOF

APP="$ROOT/android/app"
# SDL's Java glue must match the SDL version (SDLActivity checks it at start)
rm -rf "$APP/src/main/java/org/libsdl"
mkdir -p "$APP/src/main/java/org/libsdl"
cp -r "$DEPS/SDL/android-project/app/src/main/java/org/libsdl/app" "$APP/src/main/java/org/libsdl/app"

# Assets: settings.ini (the native one with the Android values) + the mod. Never game data.
STAGE="$APP/src/main/assets/game"
rm -rf "$STAGE"; mkdir -p "$STAGE/mods"
cp -r "$ROOT/mod/TimeFlash" "$STAGE/mods/TimeFlash"
printf '[mods]\nTimeFlash=true\n' > "$STAGE/mods/modconfig.ini"
# GameMode / TransitionStyle / StartStage / ScreenWidth are set by the app at every start (GameFiles.java)
sed -e 's/^DevMenu=.*/DevMenu=false/' \
    -e 's/^DebugKeys=.*/DebugKeys=false/' \
    -e 's/^GameMode=.*/GameMode=rings/' \
    -e 's/^TransitionStyle=.*/TransitionStyle=tiles/' \
    -e 's/^StartStage=.*/StartStage=Title/' \
    -e 's/^FullScreen=.*/FullScreen=true/' \
    -e 's/^VSync=.*/VSync=false/' \
    -e 's/^ScreenWidth=.*/ScreenWidth=320/' \
    -e 's/^HardwareRenderer=.*/HardwareRenderer=false/' \
    -e 's/^Platform=.*/Platform=0/' \
    -e 's/^DisableTouchControls=.*/DisableTouchControls=true/' \
    "$ROOT/tools/native/settings.native.ini" > "$STAGE/settings.ini"
sed -i '1i ; Sonic CD TimeFlash for Android: written by the app at every start (GameMode, TransitionStyle, StartStage and ScreenWidth\n; come from the front screen / settings page). VSync is off on purpose: the engine paces itself to 60 Hz (90/120 Hz phones).' "$STAGE/settings.ini"
# level map (#26): object group names (names only, no art), read by MapOverlayView
cp "$ROOT/web/object-groups.json" "$APP/src/main/assets/object-groups.json"
if find "$STAGE" -iname '*.rsdk' -o -iname '*.ogg' -o -iname '*.ogv' -o -iname '*.bin' | grep -q .; then
  echo "ERROR: game data in the APK assets" >&2; exit 1
fi

# Signing: TF_KEYSTORE + TF_KEYSTORE_PASS, or fetched from OpenBao when the bao CLI is logged in (pro)
CLEAN_KS=""
if [ -z "${TF_KEYSTORE:-}" ] && command -v bao >/dev/null && bao kv get -field=key_alias kv/sonic-cd-timeflash-android >/dev/null 2>&1; then
  TF_KEYSTORE=$(mktemp --suffix=.jks); CLEAN_KS=$TF_KEYSTORE
  bao kv get -field=keystore_b64 kv/sonic-cd-timeflash-android | base64 -d > "$TF_KEYSTORE"
  TF_KEYSTORE_PASS=$(bao kv get -field=store_password kv/sonic-cd-timeflash-android)
  export TF_KEYSTORE TF_KEYSTORE_PASS
fi
trap '[ -n "$CLEAN_KS" ] && rm -f "$CLEAN_KS"' EXIT

echo "sdk.dir=$ANDROID_HOME" > "$ROOT/android/local.properties"
cd "$ROOT/android"
./gradlew --no-daemon -q assembleRelease -PABIFILTERS="$ABIS"

VER=$(sed -n "s/.*versionName '\(.*\)'.*/\1/p" "$APP/build.gradle")
mkdir -p "$ROOT/dist"
OUT="$ROOT/dist/timeflash-android-$VER.apk"
cp "$APP/build/outputs/apk/release/app-release.apk" "$OUT"
BT="$ANDROID_HOME/build-tools/34.0.0"
"$BT/apksigner" verify --print-certs "$OUT" | grep -E "Signer #1 certificate (DN|SHA-256)" || true
"$BT/aapt" dump badging "$OUT" | grep -E "^package|^application-label|^native-code|^sdkVersion|^targetSdkVersion"
echo "OK: $OUT ($(du -h "$OUT" | cut -f1))"
