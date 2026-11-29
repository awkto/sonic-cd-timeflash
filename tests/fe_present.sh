#!/bin/bash
# #36: the UI layer as it is really presented (X screenshots of the window, not the harness composite), for the OpenGL
# presentation (engine/build, the dev build) and the SDL_Renderer one (engine/build-sw, RETRO_USE_HW_RENDER=OFF = web /
# Android / release builds), plus a mouse click on "Load game".
# usage: tools/remote.sh 'tests/fe_present.sh'   (builds engine/build-sw on first use)
set -u
cd "$(dirname "$0")/.."
ROOT=$(pwd)
if [ ! -x engine/build-sw/RSDKv3 ] || [ "${REBUILD:-0}" = 1 ]; then
  cmake -S engine -B engine/build-sw -DCMAKE_BUILD_TYPE=RelWithDebInfo -DRETRO_USE_HW_RENDER=OFF >/dev/null
  nice -n 19 cmake --build engine/build-sw -j6 2>&1 | grep -E "error" ; true
fi
cp tools/settings.dev.ini game/settings.ini
sed -i 's/^StartStage=.*/StartStage=Title/; s/^StartingCategory=.*/StartingCategory=0/; s/^StartingScene=.*/StartingScene=0/' game/settings.ini
mkdir -p shots/fe_present
for v in gl sw; do
  BIN=$ROOT/engine/build/RSDKv3; [ $v = sw ] && BIN=$ROOT/engine/build-sw/RSDKv3
  for sm in 0 2; do
    sed -i "s/^ScalingMode=.*/ScalingMode=$sm/" game/settings.ini
    D=$(( 120 + RANDOM % 60 )); export DISPLAY=:$D
    Xvfb :$D -screen 0 1600x900x24 >/dev/null 2>&1 & XP=$!; sleep 1
    (cd game && SDL_AUDIODRIVER=dummy timeout 40 $BIN > $ROOT/shots/fe_present/$v-$sm.log 2>&1 &)
    sleep 6
    W=$(xdotool search --name "Sonic" 2>/dev/null | head -1); [ -z "$W" ] && W=$(xdotool search --pid $(pgrep -n RSDKv3) 2>/dev/null | head -1)
    eval $(xdotool getwindowgeometry --shell $W 2>/dev/null); echo "$v scaling=$sm window ${WIDTH:-?}x${HEIGHT:-?} at ${X:-?},${Y:-?}"
    import -window root shots/fe_present/$v-$sm-title.png
    # "Load game" is the 2nd title entry: game y = 96 + (6-5)*21/2 + 21 + 8 = 135.5 of 240, x = middle
    if [ $sm = 0 ]; then
      xdotool mousemove --window $W $((WIDTH / 2)) $((HEIGHT * 1355 / 2400)); sleep 0.3; xdotool click 1; sleep 1.5
      import -window root shots/fe_present/$v-$sm-click.png
    fi
    pkill -f "$BIN"; sleep 1; kill $XP 2>/dev/null; sleep 0.5
    grep -E "front end|TF: ui" shots/fe_present/$v-$sm.log | head -3
  done
done
sed -i "s/^ScalingMode=.*/ScalingMode=2/" game/settings.ini
