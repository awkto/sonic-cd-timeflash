#!/bin/bash
# #43-#45 media: anchored standing still vs running fast, warpstrip both directions (live and frozen), a random-pool sequence.
# Every frame captured; half-speed GIFs (2x, 40 ms) and MP4s (3x, 30 fps = half speed), contact sheets (every 4th frame, the pool every 12th).
# usage: TF_DIR=tf-trans tools/remote.sh 'tests/issue43_media.sh'   -> shots/issue43/{gif-halfspeed,mp4,sheets}/
set -u
cd "$(dirname "$0")/.."
command -v ffmpeg >/dev/null || DEBIAN_FRONTEND=noninteractive apt-get install -y -qq ffmpeg >/dev/null 2>&1
tools/setup.sh >/dev/null 2>&1  # remote.sh rsync --delete drops game/settings.ini
O=shots/issue43; rm -rf $O; mkdir -p $O/gif-halfspeed $O/mp4 $O/sheets
media() { # <run dir> <name> <title> [gif scale] [sheet stride]
  local d=$1 n=$2 t=$3 sc=${4:-2} k=${5:-4} s=$1/sheet; mkdir -p $s
  ls $d/frame*.png | awk -v k=$k 'NR % k == 1' | xargs -I{} cp {} $s/
  python3 tools/trans_sheet.py $s $O/sheets/$n "$t" 6 >/dev/null && rm -f $O/sheets/$n.gif
  ffmpeg -loglevel error -y -framerate 30 -pattern_type glob -i "$d/frame*.png" -vf "scale=iw*3:ih*3:flags=neighbor" -c:v libx264 -pix_fmt yuv420p -crf 18 $O/mp4/${n}_halfspeed.mp4
  ffmpeg -loglevel error -y -framerate 25 -pattern_type glob -i "$d/frame*.png" -vf "scale=iw*$sc:ih*$sc:flags=neighbor,split[a][b];[a]palettegen=max_colors=256:stats_mode=full[p];[b][p]paletteuse=dither=none" -loop 0 $O/gif-halfspeed/${n}_halfspeed.gif
  echo "$n: $(ls $d/frame*.png | wc -l) frames; $(grep -E 'random transition|transition (start|end)|warpstrip:' $d/run.log | sed 's/TF: //' | tr '\n' ' ')"
  rm -rf $d
}
# a run that came back without its screenshots (the harness's Xvfb start sometimes fails) is retried once, as in check_modes.sh
play() { tools/play.sh "$@" >/dev/null; [ "$(ls "$1"/frame*.png 2>/dev/null | wc -l)" -gt 1 ] || tools/play.sh "$@" >/dev/null; }
R=$HOME/tf43media; rm -rf $R; mkdir -p $R
# anchored vs tiles, standing still: R11A after a run, swap at 1130 (slow = 80 frames)
for st in anchored tiles; do
  RSDK_TRANS_STYLE=$st play $R/still_$st 1230 tests/r11a_trans_still.input $(seq -s, 1125 1 1218)
  media $R/still_$st ${st}_standing_still "R11A standing still, $st (live, slow), swap at 1130"
done
# anchored vs tiles, running fast: R12A running right (swap at 540) and R11A running right (swap at 860)
for st in anchored tiles; do
  STAGE_POS=4 RSDK_TRANS_STYLE=$st play $R/run12_$st 640 tests/r12a_trans.input $(seq -s, 530 1 630)
  media $R/run12_$st ${st}_running_R12A "R12A running right fast, $st (live, slow), swap at 540"
done
RSDK_TRANS_STYLE=anchored play $R/run11 960 tests/r11a_trans.input $(seq -s, 850 1 950)
media $R/run11 anchored_running_R11A "R11A running right, anchored (live, slow), swap at 860"
# warpstrip: running right (strip right to left) and left (left to right), live and frozen
for lv in 1 0; do mode=$([ $lv = 1 ] && echo live || echo frozen)
  for d in right left; do
    if [ $d = right ]; then S=540; inp=tests/r12a_trans.input; else S=620; inp=tests/r12a_trans_left.input; fi
    STAGE_POS=4 RSDK_TRANS_STYLE=warpstrip RSDK_TRANS_LIVE=$lv play $R/ws_${d}_$mode $((S + 100)) $inp $(seq -s, $((S - 10)) 1 $((S + 90)))
    media $R/ws_${d}_$mode warpstrip_running_${d}_$mode "R12A running $d, warpstrip ($mode, slow), swap at $S"
  done
done
# warpstrip at the slower speed (wider strip)
STAGE_POS=4 RSDK_TRANS_STYLE=warpstrip RSDK_TRANS_SPEED=slower play $R/ws_slower 680 tests/r12a_trans.input $(seq -s, 530 1 670)
media $R/ws_slower warpstrip_running_right_slower "R12A running right, warpstrip (live, slower: 72 px strip, 120 frames), swap at 540"
# random pool: six travels in R11A (pool_swaps.input), slow speed
RSDK_TRANS_STYLE=tiles,anchored,sweep,wind,rip,warpstrip play $R/pool 1400 tests/pool_swaps.input $(seq -s, 850 1 1395)
media $R/pool random_pool_sequence "R11A, six travels, TransitionStyle=tiles,anchored,sweep,wind,rip,warpstrip (live, slow)" 1 12
ls -la $O/*
