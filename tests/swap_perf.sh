#!/bin/bash
# Swap timing: runs a swap test N times (no screenshots, so frame times are clean) and prints the swap-time lines.
# usage: tests/swap_perf.sh <r11a|r31a> [runs] ; env RSDK_SWAP_RELOAD=1 measures the old reload path.
set -u
cd "$(dirname "$0")/.."
T=${1:-r11a}; N=${2:-3}
case $T in r31a) export STAGE_POS=10;; r13c) export STAGE_POS=8;; *) export STAGE_POS=0;; esac
for i in $(seq 1 $N); do
  tools/play.sh shots/perf_${T}_$i 960 tests/${T}_debug_swap.input >/dev/null
  echo "--- run $i"
  grep "TF: swap frame\|TF: prof swap\|frametime\|act-start snapshots\|snapshots ready" shots/perf_${T}_$i/run.log | sed 's/^TF: //'
done
