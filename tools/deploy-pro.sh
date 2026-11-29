#!/bin/bash
# Deploy a TimeFlash release on pro (run on pro, not in CI). Nothing is compiled here.
#   tools/deploy-pro.sh v0.4.1 [--dry-run] [--new-in "text"] [--from-dir <dir>]
# 1. downloads the release assets (gh release download), or takes them from --from-dir (e.g. `gh run download` output)
# 2. APK -> $SITE/apk/ and $SITE/apk/index.html regenerated (version, link, "New in" line)
# 3. Linux/Windows packages -> $BUILDS/
# 4. LAN web build: the release's no-data web tarball + local Data.rsdk + bundled config.js -> rsync to $SITE
#    (keeps $SITE/apk and $SITE/transitions). Game data never goes through GitHub.
# "New in": --new-in, else the release notes' change bullets, else a generic line.
# Env overrides: SITE (~/soniccd/site), BUILDS, DATA_RSDK, REPO (awkto/sonic-cd-timeflash)
set -euo pipefail
TAG=""; DRY=0; NEWIN=""; FROM=""
while [ $# -gt 0 ]; do
  case "$1" in
    --dry-run) DRY=1;;
    --new-in) NEWIN="$2"; shift;;
    --from-dir) FROM="$(realpath "$2")"; shift;;
    -h|--help) sed -n 2,13p "$0"; exit 0;;
    v*) TAG="$1";;
    *) echo "unknown argument: $1" >&2; exit 2;;
  esac
  shift
done
[ -n "$TAG" ] || { echo "usage: $0 <tag> [--dry-run] [--new-in text] [--from-dir dir]" >&2; exit 2; }
VER="${TAG#v}"
REPO="${REPO:-awkto/sonic-cd-timeflash}"
SITE="${SITE:-$HOME/soniccd/site}"
BUILDS="${BUILDS:-/home/altanc/sessions/sonid-cd-flash/builds}"
DATA_RSDK="${DATA_RSDK:-/home/altanc/sessions/sonid-cd-flash/tf-lead/game/Data.rsdk}"
[ -f "$DATA_RSDK" ] || { echo "Data.rsdk not found: $DATA_RSDK" >&2; exit 1; }
LOW="nice -n 19 ionice -c3"
run() { if [ $DRY = 1 ]; then echo "DRY: $*"; else "$@"; fi; }

W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
A="$W/assets"; mkdir -p "$A"
if [ -n "$FROM" ]; then
  find "$FROM" -type f \( -name '*.apk' -o -name '*.tar.gz' -o -name '*.zip' -o -name notes.md \) -exec cp {} "$A/" \;
else
  gh release download "$TAG" -R "$REPO" -D "$A"
  gh release view "$TAG" -R "$REPO" --json body -q .body > "$A/notes.md"
fi
APK=$(ls "$A"/timeflash-android-*.apk | head -1); APKN=$(basename "$APK")
for f in "$APK" "$A/timeflash-linux-x86_64.tar.gz" "$A/timeflash-windows-x64.zip" "$A/timeflash-web.tar.gz"; do
  [ -f "$f" ] || { echo "missing asset: $f" >&2; exit 1; }
done
# never ship game data from the release side, and make sure the web tarball is the no-data one
tar -tzf "$A/timeflash-web.tar.gz" | grep -qiE '\.rsdk$' && { echo "web tarball contains .rsdk, refusing" >&2; exit 1; }
unzip -tqq "$APK" >/dev/null
if command -v apksigner >/dev/null; then apksigner verify "$APK" >/dev/null || { echo "APK signature invalid" >&2; exit 1; }; fi

if [ -z "$NEWIN" ] && [ -f "$A/notes.md" ]; then
  NEWIN=$(grep -E '^- ' "$A/notes.md" | sed 's/^- //; s/ *(#[0-9, #]*)$//' | head -6 | paste -sd';' | sed 's/;/; /g')
fi
[ -n "$NEWIN" ] || NEWIN="see the release notes on GitHub"
NEWIN_ESC=$(printf '%s' "$NEWIN" | sed 's/&/\&amp;/g; s/</\&lt;/g; s/>/\&gt;/g')
DSIZE=$(( $(stat -c %s "$DATA_RSDK") / 1048576 ))

# --- APK page (same style as before; version, link and "New in" are the data) ---
IDX="$W/apk-index.html"
cat > "$IDX" <<HTML
<!doctype html><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>TimeFlash APK</title>
<style>body{font:16px system-ui;background:#121218;color:#e8e8f0;padding:16px}a{display:block;padding:14px;margin:10px 0;background:#e8b830;color:#0c0c14;border-radius:10px;text-decoration:none;font-weight:700;text-align:center}p{color:#9a9ab0}</style>
<h2>Sonic CD TimeFlash ${VER}</h2>
<a href="${APKN}">Download APK</a>
<a href="../Data.rsdk" download="Data.rsdk">Download Data.rsdk (${DSIZE} MB)</a>
<p>Android 8+. First start asks for your Data.rsdk (pick it with the file picker; it is copied once).</p>
<p>New in ${VER}: ${NEWIN_ESC}.</p>
<p>Portrait by default; landscape, full screen, controls in Settings (gear). A jump. Free: X Past, Y Present, B Future (again = other Future). Rings: X back / B forward in time, 10 rings. Modern: posts are credits, X/B arm, then run at top speed.</p>
HTML

# --- LAN web build: no-data web + Data.rsdk + bundled config (what build-wasm.sh --bundle does) ---
tar -C "$W" -xzf "$A/timeflash-web.tar.gz"       # -> $W/web
WEB="$W/web"; [ -f "$WEB/RSDKv3.wasm" ] || { echo "web tarball looks wrong" >&2; exit 1; }
cp "$DATA_RSDK" "$WEB/Data.rsdk"
# keep the release's config.js (it carries the version), switch it to the bundled data
if grep -q 'bundled: false' "$WEB/config.js" 2>/dev/null; then sed -i 's/bundled: false/bundled: true, dataUrl: "Data.rsdk"/' "$WEB/config.js"
else echo "window.TF_CONFIG = { bundled: true, dataUrl: \"Data.rsdk\", version: \"$TAG\" };" > "$WEB/config.js"; fi

echo "== $TAG: apk=$APKN new-in: $NEWIN"
run mkdir -p "$SITE/apk" "$BUILDS"
run cp "$APK" "$SITE/apk/$APKN"
run cp "$IDX" "$SITE/apk/index.html"
run cp "$A/timeflash-android-"*.apk "$A/timeflash-linux-x86_64.tar.gz" "$A/timeflash-windows-x64.zip" "$BUILDS/"
if [ $DRY = 1 ]; then
  echo "DRY: rsync -a --delete --exclude transitions --exclude apk $WEB/ $SITE/  (itemized below)"
  $LOW rsync -ani --delete --exclude transitions --exclude apk "$WEB/" "$SITE/" | grep -v '^\.' | head -30 || true
  echo "--- apk/index.html would be:"; sed -n 5,9p "$IDX"
else
  $LOW rsync -a --delete --exclude transitions --exclude apk "$WEB/" "$SITE/"
  echo "deployed $TAG: https://soniccd.pro.dnsif.ca/ and /apk/"
fi
