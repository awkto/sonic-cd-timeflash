#!/bin/bash
# Runs tools/map-test.js (overlay + standalone) against dist/web-bundled on the build droplet. Output in shots/issue26/web/.
# usage: tools/remote.sh 'tools/map-test.sh [overlay|standalone|all]'   env: ACTS, START, PHONE, PORT
set -u
cd "$(dirname "$0")/.."
WHAT=${1:-all}; PORT=${PORT:-8126}
export PUPPETEER=${PUPPETEER:-/root/pt/node_modules/puppeteer}
mkdir -p shots/issue26/web
(cd dist/web-bundled && exec python3 -m http.server $PORT >/dev/null 2>&1) & SP=$!
sleep 1
for m in overlay standalone; do
  [ "$WHAT" = all ] || [ "$WHAT" = $m ] || continue
  d=shots/issue26/web/$m${PHONE:+-phone}; rm -rf "$d"; mkdir -p "$d"
  timeout 900 nice node tools/map-test.js "http://localhost:$PORT/" "$d" $m > "$d/out.txt" 2>&1
  echo "== $m: $(grep -c '^shot' "$d/out.txt") shots"; grep -v '^shot' "$d/out.txt" | cut -c1-400
done
kill $SP
