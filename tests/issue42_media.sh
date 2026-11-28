#!/bin/bash
# Side-by-side media for #42: classic (left) | mania (right), same input, every frame.
# usage: tools/remote.sh 'tests/issue42_media.sh'  -> shots/issue42/{jump,slope,fall,travel,all}.mp4 + .gif (real time, gif at 30 fps)
# Scenarios: jumping on flat ground, the R11A run (slopes, a loop), a fall from the sky, time travel on the ground / rising / falling.
# A faint line marks the focus row (104) on both sides; Sonic's centre is on it when the camera is locked.
set -u
cd "$(dirname "$0")/.."
cp tools/settings.dev.ini game/settings.ini
OUT=shots/issue42; mkdir -p $OUT; rm -f $OUT/*.mp4 $OUT/*.gif
seqc() { seq -s, "$1" "$2"; }
# name input exit first last
SCEN="jump tests/cam_jump.input 420 236 410
slope tests/hold_right.input 560 200 540
fall tests/cam_fall.input 380 236 370
travel tests/cam_travel.input 570 290 560"
FONT=$(fc-match -f '%{file}' 'DejaVu Sans:bold' 2>/dev/null)
echo "$SCEN" | while read -r n in ex a b; do
    for c in classic mania; do
        RSDK_TF_CAMERA=$c STAGE_POS=0 tools/play.sh shots/m42_${n}_$c $ex $in "$(seqc $a $b)" >/dev/null < /dev/null
    done
    lab() { echo "drawtext=fontfile=$FONT:text='$1':x=w-tw-8:y=h-th-8:fontsize=14:fontcolor=white:box=1:boxcolor=black@0.6:boxborderw=3"; }
    line="drawbox=x=0:y=104:w=iw:h=1:color=white@0.35:t=fill"
    ffmpeg -nostdin -loglevel error -y -framerate 60 -start_number $a -i shots/m42_${n}_classic/frame%05d.png -framerate 60 -start_number $a -i shots/m42_${n}_mania/frame%05d.png \
        -filter_complex "[0]$line,$(lab "CLASSIC  ($n)")[l];[1]$line,$(lab "MANIA  ($n)")[r];[l]pad=iw+4:ih:0:0:gray[lp];[lp][r]hstack=2,scale=iw*2:ih*2:flags=neighbor[v]" \
        -map "[v]" -c:v libx264 -pix_fmt yuv420p -crf 18 $OUT/$n.mp4
    ffmpeg -nostdin -loglevel error -y -i $OUT/$n.mp4 -vf "fps=30,scale=852:-1:flags=neighbor,split[s0][s1];[s0]palettegen=max_colors=128[p];[s1][p]paletteuse=dither=none" $OUT/$n.gif
    echo "$n: $(ls -la $OUT/$n.mp4 $OUT/$n.gif | awk '{print $5}' | tr '\n' ' ')"
done
printf "file '%s.mp4'\n" jump slope fall travel > $OUT/list.txt
(cd $OUT && ffmpeg -nostdin -loglevel error -y -f concat -safe 0 -i list.txt -c copy all.mp4 && rm list.txt)
ffmpeg -nostdin -loglevel error -y -i $OUT/all.mp4 -vf "fps=30,scale=852:-1:flags=neighbor,split[s0][s1];[s0]palettegen=max_colors=128[p];[s1][p]paletteuse=dither=none" $OUT/all.gif
ls -la $OUT
