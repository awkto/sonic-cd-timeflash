#!/bin/bash
# Verify a native package on a build host: extract it, drop in game/Data.rsdk (test only), boot R11A under Xvfb, scripted
# input (hold right, then F2/F3/F4/F1 swaps), screenshots -> shots/native/<mode>/
# usage: tools/native/verify.sh linux|container|wine      (container = clean ubuntu:22.04 with only basic X libs)
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
MODE="$1"; W=$(mktemp -d /tmp/tfverify.XXXX); OUT="$ROOT/shots/native/$MODE"; rm -rf "$OUT"; mkdir -p "$OUT"
FRAMES=300,760,764,800,805,845,850,880,885
case $MODE in
  wine) unzip -q "$ROOT/dist/timeflash-windows-x64.zip" -d "$W"; P="$W/timeflash-windows-x64"; BIN='wine ./RSDKv3.exe';;
  *)    tar -C "$W" -xzf "$ROOT/dist/timeflash-linux-x86_64.tar.gz"; P="$W/timeflash-linux-x86_64"; BIN='./run.sh';;
esac
cp "$ROOT/game/Data.rsdk" "$P/Data.rsdk"
sed -i 's/^StartingCategory=.*/StartingCategory=1/' "$P/settings.ini"     # boot straight into R11A (copy only)
mkdir -p "$P/out"
ENVV="RSDK_DEBUG_SWAP=1 RSDK_EXIT_FRAME=900 RSDK_TURBO=1 RSDK_SEED=1 RSDK_TRACE=out/trace.txt RSDK_INPUT=$ROOT/tests/r11a_debug_swap.input RSDK_SHOT_FRAMES=$FRAMES RSDK_SHOT_DIR=out SDL_AUDIODRIVER=dummy"
if [ $MODE = container ]; then
  docker run --rm -v "$P:/game" -v "$ROOT/tests:/tests:ro" ubuntu:22.04 bash -c "
    export DEBIAN_FRONTEND=noninteractive; apt-get update -q >/dev/null && apt-get install -y -q xvfb libx11-6 libxext6 libxcursor1 libxi6 libxrandr2 libxss1 libxfixes3 libxxf86vm1 libgl1 >/dev/null 2>&1
    ! ldconfig -p | grep -qE 'libSDL2|libogg|libvorbis|libtheora' || echo 'WARNING: system has these libs' 
    cd /game; (Xvfb :9 -screen 0 1280x720x24 >/dev/null 2>&1 &); sleep 2
    export DISPLAY=:9 $(echo $ENVV | sed 's#RSDK_INPUT=[^ ]*#RSDK_INPUT=/tests/r11a_debug_swap.input#')
    ldd ./RSDKv3 | grep -E 'SDL|ogg|vorbis|theora'
    timeout 300 ./run.sh > out/run.log 2>&1; echo exit=\$? | tee out/exit.txt"
else
  Xvfb :77 -screen 0 1280x720x24 >/dev/null 2>&1 & XP=$!; sleep 1
  cd "$P"; export DISPLAY=:77 WINEDEBUG=-all WINEPREFIX=/root/.wine-tf
  [ $MODE = wine ] && wineboot -i >/dev/null 2>&1
  env $ENVV timeout 600 $BIN > out/run.log 2>&1; echo exit=$? | tee out/exit.txt
  kill $XP
fi
cp "$P"/out/* "$OUT/"; ls "$OUT"; tail -5 "$OUT/run.log"; tail -2 "$OUT/trace.txt"
rm -rf "$W"
