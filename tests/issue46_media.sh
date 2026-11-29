#!/bin/bash
# #46 anchored v2 media: running start (R12A, R11A), standing still, still then running, a turn round, running left, frozen mode.
# Every frame of the transition captured; contact sheets (every Kth frame), half-speed GIFs (2x) and MP4s (3x, 30 fps).
# usage: TF_DIR=tf-anch tools/remote.sh 'tests/issue46_media.sh [names]'   -> shots/issue46/{sheets,gif-halfspeed,mp4}/ + summary.txt
set -u
cd "$(dirname "$0")/.."
command -v ffmpeg >/dev/null || DEBIAN_FRONTEND=noninteractive apt-get install -y -qq ffmpeg >/dev/null 2>&1
tools/setup.sh >/dev/null 2>&1  # remote.sh rsync --delete drops game/settings.ini
O=shots/issue46; [ -z "$*" ] && rm -rf $O; mkdir -p $O/gif-halfspeed $O/mp4 $O/sheets
media() { # <run dir> <name> <title> <sheet stride>
  local d=$1 n=$2 t=$3 k=$4 s=$1/sheet; mkdir -p $s
  ls $d/frame*.png | awk -v k=$k 'NR % k == 1' | xargs -I{} cp {} $s/
  python3 tools/trans_sheet.py $s $O/sheets/$n "$t" 6 >/dev/null && rm -f $O/sheets/$n.gif
  ffmpeg -nostdin -loglevel error -y -framerate 30 -pattern_type glob -i "$d/frame*.png" -vf "scale=iw*3:ih*3:flags=neighbor" -c:v libx264 -pix_fmt yuv420p -crf 18 $O/mp4/${n}_halfspeed.mp4
  ffmpeg -nostdin -loglevel error -y -framerate 25 -pattern_type glob -i "$d/frame*.png" -vf "scale=iw*2:ih*2:flags=neighbor,split[a][b];[a]palettegen=max_colors=256:stats_mode=full[p];[b][p]paletteuse=dither=none" -loop 0 $O/gif-halfspeed/${n}_halfspeed.gif
  echo "$n: $(ls $d/frame*.png | wc -l) frames captured; $(grep -E 'transition (start|end)' $d/run.log | sed 's/TF: //' | tr '\n' ' ')" | tee -a $O/summary.txt
  rm -rf $d
}
R=$HOME/tf46media; rm -rf $R; mkdir -p $R
want() { [ -z "${SEL:-}" ] || case " $SEL " in *" $1 "*) return 0;; *) return 1;; esac; }
SEL="$*"
export RSDK_TRANS_STYLE=anchored
# name stage input swap-frame frames-after stride title [env]
while IFS='|' read -r n pos inp sw after k title envs; do
  [ -z "$n" ] && continue; want $n || continue
  env $envs STAGE_POS=$pos tools/play.sh $R/$n $((sw + after + 5)) $inp $(seq -s, $((sw - 2)) 1 $((sw + after))) >/dev/null </dev/null
  [ "$(ls $R/$n/frame*.png 2>/dev/null | wc -l)" -gt 1 ] || env $envs STAGE_POS=$pos tools/play.sh $R/$n $((sw + after + 5)) $inp $(seq -s, $((sw - 2)) 1 $((sw + after))) >/dev/null </dev/null
  media $R/$n anchored_$n "$title" $k
done <<'LIST'
running_R12A|4|tests/r12a_trans.input|540|80|2|R12A running right fast, anchored (live, slow), swap at 540, every 2nd frame|
running_R11A|0|tests/r11a_trans.input|860|250|6|R11A running right, anchored (live, slow), swap at 860, every 6th frame|
standing_still|0|tests/r11a_trans_still.input|1130|300|10|R11A standing still, anchored (live, slow), swap at 1130, every 10th frame|
still_then_left|0|tests/r11a_anch_still_left.input|1130|300|10|R11A standing still facing right at the swap (1130), runs LEFT from 1250, every 10th frame|
turn_round|0|tests/r11a_anch_turn.input|860|220|6|R11A running right, swap at 860, turns round at 880 and runs left, every 6th frame|
running_left_R12A|4|tests/r12a_trans_left.input|620|250|6|R12A running left, anchored (live, slow), swap at 620, every 6th frame|
frozen_R12A|4|tests/r12a_trans.input|540|80|2|R12A running right fast, anchored (FROZEN, slow), swap at 540, every 2nd frame|RSDK_TRANS_LIVE=0
LIST
ls -la $O/sheets
