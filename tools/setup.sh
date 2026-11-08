#!/bin/bash
# Build the engine and prepare a runnable game/ dir.
# usage: tools/setup.sh /path/to/Data.rsdk      (Data.rsdk is NOT in git, it's your own game copy)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DATA="${1:-$ROOT/game/Data.rsdk}"
if ! dpkg -s libsdl2-dev libglew-dev libogg-dev libtheora-dev libvorbis-dev xvfb xdotool imagemagick >/dev/null 2>&1; then
  sudo DEBIAN_FRONTEND=noninteractive apt-get install -y -q build-essential cmake libsdl2-dev libglew-dev libglfw3-dev \
    libogg-dev libtheora-dev libvorbis-dev xvfb xdotool imagemagick ffmpeg
fi
cmake -S "$ROOT/engine" -B "$ROOT/engine/build" -DCMAKE_BUILD_TYPE=RelWithDebInfo >/dev/null
nice -n 19 cmake --build "$ROOT/engine/build" -j"$(( $(nproc) > 6 ? 6 : $(nproc) ))"
mkdir -p "$ROOT/game/mods"
[ -f "$ROOT/game/Data.rsdk" ] || cp "$DATA" "$ROOT/game/Data.rsdk"
ln -sfn ../engine/build/RSDKv3 "$ROOT/game/RSDKv3"
ln -sfn ../../mod/TimeFlash "$ROOT/game/mods/TimeFlash"
printf '[mods]\nTimeFlash=true\n' > "$ROOT/game/mods/modconfig.ini"
[ -f "$ROOT/game/settings.ini" ] || cp "$ROOT/tools/settings.dev.ini" "$ROOT/game/settings.ini"
grep -q "^\[TimeFlash\]" "$ROOT/game/settings.ini" || printf '\n[TimeFlash]\nDebugSwap=true\n' >> "$ROOT/game/settings.ini"
echo "OK: run with tools/run.sh"
