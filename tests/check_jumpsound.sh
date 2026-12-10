#!/bin/bash
# Regression test for the jump sound setting (#60): [TimeFlash] JumpSound=cd|classic|hybrid, and the jump volume (#69): JumpVolume=1-100 (#77: the pick lists offer 100 / 50 / 20).
# cd = the game's own Global/Jump.wav; classic / hybrid = TimeFlash's own sounds (mod/TimeFlash/Data/SoundFX/Global/JumpClassic.wav,
# JumpHybrid.wav, made by tools/gen-jump.py), loaded into the jump's global SFX slot (0, SFX_G_JUMP in the scripts).
# usage: tools/remote.sh 'tests/check_jumpsound.sh'     (needs the built game; about a minute)
# RSDK_SFX_LOG=1 logs every sound effect with the name of the file in its slot ("TF: sfx frame=N id=0 Global/JumpHybrid.wav ...").
set -u
cd "$(dirname "$0")/.."
fail=0
ok()  { echo "  ok:   $1"; }
bad() { echo "  FAIL: $1"; fail=1; }
export STAGE_POS=0 RSDK_SFX_LOG=1 RSDK_TF_GAMEMODE=free
play() { tools/play.sh "$@" > "$1.play"; [ "$(wc -l < "$1/trace.txt" 2>/dev/null || echo 0)" -gt 1 ] || tools/play.sh "$@" > "$1.play"; }
jumps() { grep -o "^TF: sfx frame=[0-9]* id=0 [^ ]*" "$1/run.log" | sed 's/.*frame=\([0-9]*\) id=0 Global\/\(.*\)\.wav/\1:\2/' | tr '\n' ' ' | sed 's/ $//'; }
exited() { grep -q "^exit=0 " "$1.play" && [ "$(tail -1 "$1/trace.txt" | awk '{print $1}')" -ge "$(($2 - 1))" ]; }
mkdir -p shots
cp tools/settings.dev.ini game/settings.ini   # remote.sh rsync --delete drops it; the tests below edit it

echo "== files: our two sounds are in the mod, 16-bit mono 44.1 kHz, about the original's loudness, and tools/gen-jump.py makes them"
for f in JumpClassic JumpHybrid; do
  p=mod/TimeFlash/Data/SoundFX/Global/$f.wav
  r=$(python3 -c "
import wave, sys, array
w = wave.open(sys.argv[1]); a = array.array('h', w.readframes(w.getnframes()))
print(w.getnchannels(), w.getsampwidth() * 8, w.getframerate(), int(len(a) * 1000 / w.getframerate()), round(max(abs(x) for x in a) / 32768, 2))" $p 2>&1)
  set -- $r
  [ "${1:-}/${2:-}/${3:-}" = 1/16/44100 ] && [ "${4:-0}" -gt 250 ] && [ "${4:-0}" -lt 600 ] && awk -v p=${5:-9} 'BEGIN{exit !(p >= 0.6 && p <= 0.85)}' \
    && ok "$f.wav: mono 16-bit 44.1 kHz, $4 ms, peak $5" || bad "$f.wav: $r"
done
if python3 -c "import numpy" 2>/dev/null; then
  G=$(mktemp -d)
  python3 tools/gen-jump.py "$G/c.wav" '{"hf":345,"ht":68,"sf":452,"ef":1390,"st":355,"ac":0.55,"du":0.5,"ro":0}'
  python3 -c "import importlib.util as u, sys; s = u.spec_from_file_location('g', 'tools/gen-jump.py'); g = u.module_from_spec(s); s.loader.exec_module(g); g.save(sys.argv[1], g.gen(g.PRESETS['JumpHybrid.wav']))" "$G/h.wav"
  cmp -s "$G/c.wav" mod/TimeFlash/Data/SoundFX/Global/JumpClassic.wav && cmp -s "$G/h.wav" mod/TimeFlash/Data/SoundFX/Global/JumpHybrid.wav \
    && ok "tools/gen-jump.py reproduces both files byte for byte" || bad "tools/gen-jump.py output differs from the committed wavs"
  rm -rf "$G"
else
  echo "  skip: no numpy, generator not checked"
fi
for f in tools/native/settings.native.ini web/settings.web.ini tools/settings.dev.ini; do
  grep -q "^JumpSound=cd" $f && ok "$f: JumpSound=cd" || bad "$f: no JumpSound=cd"
done

echo "== start setting: cd (default) keeps the game's sound, classic / hybrid load ours into the jump's slot"
T=shots/js_cd; play $T 240 tests/jumpsound.input
grep -q "^TF: jump sound cd$" $T/run.log && ! grep -q "TF: jump sound .*global sfx" $T/run.log && ok "cd: nothing loaded" || bad "cd: $(grep 'TF: jump sound' $T/run.log | tr '\n' ' ')"
[ "$(jumps $T | cut -d' ' -f1 | cut -d: -f2)" = Jump ] && ok "cd: the jump plays Global/Jump.wav ($(jumps $T))" || bad "cd: jumps $(jumps $T)"
sed -i 's/^JumpSound=.*/JumpSound=classic/' game/settings.ini
T=shots/js_classic; play $T 240 tests/jumpsound.input
cp tools/settings.dev.ini game/settings.ini
grep -q "TF: jump sound classic: global sfx 0 <- Data/SoundFX/Global/JumpClassic.wav ([0-9]* ms)" $T/run.log && ok "settings.ini JumpSound=classic: $(grep -o 'global sfx 0 <- .*' $T/run.log)" || bad "classic: $(grep 'TF: jump sound' $T/run.log | tr '\n' ' ')"
[ "$(jumps $T | cut -d' ' -f1 | cut -d: -f2)" = JumpClassic ] && ok "classic: the jump plays JumpClassic.wav" || bad "classic: jumps $(jumps $T)"
T=shots/js_hybrid; RSDK_TF_JUMPSOUND=hybrid play $T 240 tests/jumpsound.input
grep -q "TF: jump sound hybrid: global sfx 0 <- Data/SoundFX/Global/JumpHybrid.wav" $T/run.log && ok "env RSDK_TF_JUMPSOUND=hybrid: $(grep -o 'global sfx 0 <- .*' $T/run.log)" || bad "hybrid: $(grep 'TF: jump sound' $T/run.log | tr '\n' ' ')"
[ "$(jumps $T | cut -d' ' -f1 | cut -d: -f2)" = JumpHybrid ] && ok "hybrid: the jump plays JumpHybrid.wav" || bad "hybrid: jumps $(jumps $T)"
cmp -s <(cut -d' ' -f1-12 shots/js_cd/trace.txt) <(cut -d' ' -f1-12 $T/trace.txt) && ok "the sound does not change the game (cd and hybrid traces identical)" || bad "traces differ between cd and hybrid"
sed -i 's/^JumpSound=.*/JumpSound=timeflash/' game/settings.ini
T=shots/js_bad; play $T 240 tests/jumpsound.input
cp tools/settings.dev.ini game/settings.ini
grep -q "^TF: jump sound cd$" $T/run.log && [ "$(jumps $T | cut -d' ' -f1 | cut -d: -f2)" = Jump ] && ok "an unknown value (JumpSound=timeflash) is cd" || bad "unknown value: $(grep 'TF: jump sound' $T/run.log | tr '\n' ' ')"

echo "== live switching (the Android / web path): every value, in the frame of a jump, during a playing jump, a burst before a jump"
T=shots/js_live; play $T 520 tests/jumpsound.input
echo "        jumps: $(jumps $T)"
seq=$(jumps $T | tr ' ' '\n' | cut -d: -f2 | tr '\n' ' ' | sed 's/ $//')
[ "$seq" = "Jump JumpClassic JumpClassic JumpHybrid Jump JumpClassic" ] && ok "jumps play cd, classic (switched in the same frame), classic, hybrid, cd, classic (after a burst)" || bad "live: $seq"
grep -q "TF: jump sound hybrid: global sfx 0 <- .*, stopped the jump that was playing" $T/run.log && ok "switch two frames into a jump: the playing jump is stopped first" || bad "no stop of the playing jump: $(grep 'TF: jump sound hybrid' $T/run.log | head -1)"
[ "$(grep -c 'TF: jump sound [a-z]*: global sfx 0 <- ' $T/run.log)" = 7 ] && ok "7 slot loads for 7 changes ($(grep -o 'global sfx 0 <- Data/SoundFX/Global/Jump[A-Za-z]*' $T/run.log | sed 's/.*Global.//' | tr '\n' ' '))" || bad "slot loads: $(grep -c 'global sfx 0 <- ' $T/run.log)"
grep -q "global sfx 0 <- Data/SoundFX/Global/Jump.wav" $T/run.log && ok "back to cd reloads Global/Jump.wav from the game data" || bad "cd not reloaded"
exited $T 520 && ok "the engine ran to the end and exited normally" || bad "the engine did not finish: $(cat $T.play)"
[ "$(grep -c 'TH: tfset jumpsound' $T/run.log)" = 7 ] && ok "7 harness switches seen" || bad "tfset lines $(grep -c 'TH: tfset jumpsound' $T/run.log)"

echo "== real-time audio (60 fps, SDL dummy driver): switching while jump sounds play, the mixer keeps running, no lock leak"
grep -q "^JumpSound=classic" game/settings.ini && ok "the last live value (classic) was written back to settings.ini on exit" || bad "settings.ini after the live run: $(grep '^JumpSound' game/settings.ini)"
cp tools/settings.dev.ini game/settings.ini
T=shots/js_rt; rm -f shots/js_rt.wav
RSDK_AUDIO_DUMP=$PWD/shots/js_rt.wav PACE=60 TIMEOUT=60 play $T 520 tests/jumpsound.input
s=$(python3 -c "import os,sys; print('%.1f' % ((os.path.getsize(sys.argv[1]) - 44) / 4 / 44100))" shots/js_rt.wav 2>/dev/null || echo 0)
exited $T 520 && ok "60 fps: exited normally" || bad "60 fps: $(cat $T.play)"
awk -v s=$s 'BEGIN{exit !(s >= 6.5)}' && ok "60 fps: $s s of mixed audio for 8.7 s of play" || bad "60 fps: only $s s of mixed audio"
[ "$(grep -cE 'TF: audio (lock leak|stall)' $T/run.log)" = 0 ] && ok "60 fps: no audio lock leak / stall" || bad "60 fps: $(grep -E 'TF: audio (lock leak|stall)' $T/run.log | head -1)"
[ "$(jumps $T | tr ' ' '\n' | cut -d: -f2 | tr '\n' ' ' | sed 's/ $//')" = "Jump JumpClassic JumpClassic JumpHybrid Jump JumpClassic" ] && ok "60 fps: same sounds as the turbo run" || bad "60 fps: $(jumps $T)"

echo "== #69 / #77 jump volume: 100 / 50 / 20 % (and any other 1-100, e.g. an older 70) of the SFX volume, whatever the jump sound (music off, the mixed output's peak)"
for f in tools/native/settings.native.ini web/settings.web.ini tools/settings.dev.ini; do
  grep -q "^JumpVolume=100" $f && ok "$f: JumpVolume=100" || bad "$f: no JumpVolume=100"
done
peak() { python3 -c "
import wave, sys, array
w = wave.open(sys.argv[1]); a = array.array('h', w.readframes(w.getnframes()))
print(max(abs(x) for x in a) if a else 0)" "$1" 2>/dev/null || echo 0; }
jv() { # <name> <env...>: a 60 fps run with the music at 0, prints the peak
  cp tools/settings.dev.ini game/settings.ini; sed -i 's/^BGMVolume=.*/BGMVolume=0.000000/' game/settings.ini
  local T=shots/jv_$1; shift; rm -f $T.wav
  env "$@" RSDK_AUDIO_DUMP=$PWD/$T.wav PACE=60 TIMEOUT=40 tools/play.sh $T 300 tests/jumpvolume.input > $T.play
  peak $T.wav
}
p100=$(jv cd100); p70=$(jv cd70 RSDK_TF_JUMPVOLUME=70); p50=$(jv cd50 RSDK_TF_JUMPVOLUME=50); p20=$(jv cd20 RSDK_TF_JUMPVOLUME=20)
h100=$(jv hy100 RSDK_TF_JUMPSOUND=hybrid); h50=$(jv hy50 RSDK_TF_JUMPSOUND=hybrid RSDK_TF_JUMPVOLUME=50)
cp tools/settings.dev.ini game/settings.ini
grep -q "TF: jump volume 50%" shots/jv_cd50/run.log && ok "env RSDK_TF_JUMPVOLUME=50 read" || bad "no 'jump volume 50%' line"
ratio() { awk -v a=$1 -v b=$2 -v lo=$3 -v hi=$4 'BEGIN{ if (b <= 0) exit 1; r = a / b; printf "%.2f", r; exit !(r >= lo && r <= hi) }'; }
r=$(ratio $p70 $p100 0.65 0.75) && ok "Sonic CD jump at 70%: peak $p70 vs $p100 ($r)" || bad "70%: peak $p70 vs $p100 ($r)"
r=$(ratio $p50 $p100 0.45 0.55) && ok "Sonic CD jump at 50%: peak $p50 vs $p100 ($r)" || bad "50%: peak $p50 vs $p100 ($r)"
r=$(ratio $p20 $p100 0.15 0.25) && ok "Sonic CD jump at 20%: peak $p20 vs $p100 ($r)" || bad "20%: peak $p20 vs $p100 ($r)"
r=$(ratio $h50 $h100 0.45 0.55) && ok "hybrid jump at 50%: peak $h50 vs $h100 ($r)" || bad "hybrid 50%: peak $h50 vs $h100 ($r)"
T=shots/jv_live; cp tools/settings.dev.ini game/settings.ini
printf '100 tfset jumpvolume 70\n' > shots/jv_live.input; tools/play.sh $T 160 shots/jv_live.input > $T.play
grep -q "^JumpVolume=70" game/settings.ini && grep -q "TF: jump volume 70%" $T/run.log && ok "live switch (tfset jumpvolume 70) applied and written back to settings.ini" || bad "live: $(grep '^JumpVolume' game/settings.ini) / $(grep 'jump volume' $T/run.log)"
T=shots/jv_old; cp tools/settings.dev.ini game/settings.ini; sed -i 's/^JumpVolume=.*/JumpVolume=70/' game/settings.ini
tools/play.sh $T 60 > $T.play
grep -q "TF: jump volume 70%" $T/run.log && ok "an older ini with JumpVolume=70 still loads (70%, not reset)" || bad "old ini: $(grep 'jump volume' $T/run.log)"
T=shots/jv_live20; cp tools/settings.dev.ini game/settings.ini
printf '100 tfset jumpvolume 20\n' > shots/jv_live20.input; tools/play.sh $T 160 shots/jv_live20.input > $T.play
grep -q "^JumpVolume=20" game/settings.ini && grep -q "TF: jump volume 20%" $T/run.log && ok "live switch to 20 applied and written back" || bad "live 20: $(grep '^JumpVolume' game/settings.ini)"
cp tools/settings.dev.ini game/settings.ini

[ $fail = 0 ] && echo "ALL OK" || echo "SOME FAILED"
exit $fail
