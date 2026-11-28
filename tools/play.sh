#!/bin/bash
# Deterministic, frame-exact headless test run (see README "Test harness").
# usage: tools/play.sh <outdir> <exit-frame> [input-file] [shot-frames,comma,separated]
# Env:  STAGE_LIST / STAGE_POS  stage to boot (default 1/0 = R11A)
#       PACE=turbo|<fps>        turbo (default, unthrottled) or fixed fps pacing (e.g. PACE=60)
#       SEED=N                  rand() seed (default 1)
# Output: <outdir>/trace.txt (one line per frame), <outdir>/run.log, <outdir>/frameNNNNN.png
set -u
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT=$(realpath -m "$1"); EXIT=$2; INPUT=${3:-}; SHOTS=${4:-}
mkdir -p "$OUT"; rm -f "$OUT"/trace.txt "$OUT"/run.log "$OUT"/frame*.png
[ -n "$INPUT" ] && INPUT=$(realpath "$INPUT")
cd "$ROOT/game"
sed -i "s/^StartingCategory=.*/StartingCategory=${STAGE_LIST:-1}/; s/^StartingScene=.*/StartingScene=${STAGE_POS:-0}/" settings.ini
DNUM=$(( 100 + RANDOM % 100 ))
Xvfb :$DNUM -screen 0 1280x720x24 >/dev/null 2>&1 & XPID=$!
sleep 1
export DISPLAY=:$DNUM SDL_AUDIODRIVER=${SDL_AUDIODRIVER:-dummy}
export RSDK_DEBUG_SWAP=${DEBUG_SWAP:-1}   # F1-F4 period swap on (set DEBUG_SWAP=0 to test vanilla hotkeys, DEBUG_SWAP=ini = settings.ini decides)
[ "${DEBUG_SWAP:-}" = ini ] && unset RSDK_DEBUG_SWAP
# F1-F4 use the current transition (#19): the swap tests want the hard cut, so the debug-mode runs default to "instant";
# gameplay/both/RSDK_TF_GAMEMODE runs and anything that sets RSDK_TRANS_STYLE itself get the settings.ini style (sweep) or what they asked for.
if [ -z "${RSDK_TRANS_STYLE:-}" ] && [ "${TF_MODE:-debug}" = debug ] && [ -z "${RSDK_TF_GAMEMODE:-}" ]; then export RSDK_TRANS_STYLE=instant; fi
export RSDK_TF_MODE=${TF_MODE:-debug}   # gameplay warp off unless TF_MODE=gameplay|both (settings.ini Mode is ignored by the tests)
# TF_MODE=ini: settings.ini GameMode/Mode decide; RSDK_TF_GAMEMODE=classic|modern|free|debug (#20) wins over RSDK_TF_MODE anyway
[ "${TF_MODE:-}" = ini ] && unset RSDK_TF_MODE
export RSDK_EXIT_FRAME=$EXIT RSDK_TRACE="$OUT/trace.txt" RSDK_SEED=${SEED:-1}
case "${PACE:-turbo}" in turbo) export RSDK_TURBO=1;; *) export RSDK_FIXED_FPS=$PACE;; esac
[ -n "$INPUT" ] && export RSDK_INPUT="$INPUT"
[ -n "$SHOTS" ] && export RSDK_SHOT_FRAMES="$SHOTS" RSDK_SHOT_DIR="$OUT"
timeout ${TIMEOUT:-300} nice -n 10 ./RSDKv3 > "$OUT/run.log" 2>&1 < /dev/null
RC=$?
kill $XPID 2>/dev/null
echo "exit=$RC trace=$(wc -l < "$OUT/trace.txt" 2>/dev/null) lines out=$OUT"
