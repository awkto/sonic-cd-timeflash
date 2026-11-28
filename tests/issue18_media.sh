#!/bin/bash
# Full-frame captures (every frame S-15..S+55, live) of R12A running right (S=540) and left (S=620) for the given styles, then
# mp4 (60 / 30 fps, 3x) and gif (50 / 25 fps, 2x, no dither) named <style>_{right,left}_{realtime,halfspeed}.{mp4,gif} in shots/media/.
# usage: TF_DIR=tf17 tools/remote.sh 'tests/issue18_media.sh sweep'
set -u
cd "$(dirname "$0")/.."
command -v ffmpeg >/dev/null || DEBIAN_FRONTEND=noninteractive apt-get install -y -qq ffmpeg >/dev/null 2>&1
tools/setup.sh >/dev/null 2>&1
O=shots/media; mkdir -p $O
for st in ${1:-sweep}; do
  for d in right left; do
    if [ $d = right ]; then S=540; inp=tests/r12a_trans.input; else S=620; inp=tests/r12a_trans_left.input; fi
    out=$(mktemp -d)
    STAGE_POS=4 RSDK_TRANS_STYLE=$st RSDK_TRANS_LIVE=1 tools/play.sh $out $((S + 60)) $inp $(seq -s, $((S - 15)) 1 $((S + 55))) >/dev/null 2>&1
    echo "$st $d frames=$(ls $out/frame*.png | wc -l) $(grep 'transition start' $out/run.log | sed 's/.*ms//')"
    ffmpeg -loglevel error -y -framerate 60 -pattern_type glob -i "$out/frame*.png" -vf "scale=iw*3:ih*3:flags=neighbor" -c:v libx264 -pix_fmt yuv420p -crf 18 $O/${st}_${d}_realtime.mp4
    ffmpeg -loglevel error -y -framerate 30 -pattern_type glob -i "$out/frame*.png" -vf "scale=iw*3:ih*3:flags=neighbor" -c:v libx264 -pix_fmt yuv420p -crf 18 $O/${st}_${d}_halfspeed.mp4
    for sp in 50:realtime 25:halfspeed; do fps=${sp%%:*}; nm=${sp##*:}
      ffmpeg -loglevel error -y -framerate $fps -pattern_type glob -i "$out/frame*.png" -vf "scale=iw*2:ih*2:flags=neighbor,split[a][b];[a]palettegen=max_colors=256:stats_mode=full[p];[b][p]paletteuse=dither=none" -loop 0 $O/${st}_${d}_$nm.gif
    done
    mkdir -p shots/issue18; python3 tools/trans_sheet.py $out shots/issue18/${st}_${d}_live "R12A running $d, $st (live), swap at frame $S" 6 >/dev/null 2>&1
    rm -rf $out
  done
done
ls -la $O
