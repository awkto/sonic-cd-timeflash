#!/bin/bash
# Sync this repo (incl. your local game/Data.rsdk) to a remote build host over ssh, run a command there, pull shots/ back.
# Handy when the builds and the headless test runs should not load your own machine. The host is yours: game data is
# copied there for testing only; never use this to put Data.rsdk anywhere public.
# usage: tools/remote.sh '<command run in repo root on the remote build host>'
# Outputs written under shots/ (traces, logs, PNGs) are pulled back; use e.g. tools/play.sh shots/run1 ...
#   e.g. tools/remote.sh 'tools/setup.sh && tools/run.sh 8 shots/smoke'
# Env: TF_HOST (ssh destination, e.g. user@buildhost; default: the contents of tools/.remote-host, which is gitignored),
#      TF_DIR (remote dir under ~, default tf)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
HOST="${TF_HOST:-$(cat "$ROOT/tools/.remote-host" 2>/dev/null)}"
[ -n "$HOST" ] || { echo "set TF_HOST or tools/.remote-host"; exit 1; }
DIR="${TF_DIR:-tf}"
rsync -az --no-t --delete --exclude engine/build --exclude engine/build-wasm --exclude dist --exclude shots --exclude 'game/RSDKv3' --exclude 'game/mods' \
  --exclude 'game/*.bin' "$ROOT/" "$HOST:~/$DIR/"
ssh "$HOST" "cd ~/$DIR && $1"
mkdir -p "$ROOT/shots"; rsync -az "$HOST:~/$DIR/shots/" "$ROOT/shots/" 2>/dev/null || true
