#!/bin/bash
# Headless run under Xvfb. Writes <out>.log and screenshots.
# usage: tools/run.sh <seconds> <outprefix> [input-script.sh]
#   input-script.sh is sourced with $OUT set and DISPLAY pointing at the game; use
#   `key <keysym> [holdsecs]`, `shot <name>`, `wait <secs>` helpers below.
# Env: STAGE_LIST / STAGE_POS override StartingCategory/StartingScene (default 1/0 = R11A).
set -u
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SECS=$1; OUT=$(realpath -m "$2"); INPUT=${3:-}
mkdir -p "$(dirname "$OUT")"
cd "$ROOT/game"
sed -i "s/^StartingCategory=.*/StartingCategory=${STAGE_LIST:-1}/; s/^StartingScene=.*/StartingScene=${STAGE_POS:-0}/" settings.ini
DNUM=$(( 90 + RANDOM % 100 ))
export DISPLAY=:$DNUM
Xvfb :$DNUM -screen 0 1280x720x24 >/dev/null 2>&1 & XPID=$!
sleep 1
SDL_AUDIODRIVER=${SDL_AUDIODRIVER:-dummy} timeout $(( SECS + 30 )) nice -n 10 ./RSDKv3 > "$OUT.log" 2>&1 & GPID=$!
key()  { xdotool keydown "$1"; sleep "${2:-0.1}"; xdotool keyup "$1"; }
down() { xdotool keydown "$1"; }
up()   { xdotool keyup "$1"; }
shot() { import -window root "$OUT-$1.png"; }
wait_s() { sleep "$1"; }
if [ -n "$INPUT" ]; then source "$INPUT"; else sleep "$SECS"; shot final; fi
kill $GPID 2>/dev/null; sleep 0.5; kill -9 $GPID 2>/dev/null; kill $XPID 2>/dev/null
echo "log: $OUT.log"; ls "$OUT"-*.png 2>/dev/null
