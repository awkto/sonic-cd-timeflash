#!/bin/bash
# Fails if any release artifact contains game data (.rsdk, videos, ogg/ani/gif assets) or an oversized member.
# usage: tools/ci/guard-artifacts.sh <file>...   (.apk/.zip, .tar.gz)
set -eu
bad=0
for f in "$@"; do
  case "$f" in
    *.apk|*.zip) list=$(unzip -Z1 "$f") ;;
    *.tar.gz|*.tgz) list=$(tar -tzf "$f") ;;
    *) echo "guard: unknown type $f" >&2; exit 1 ;;
  esac
  hits=$(printf '%s\n' "$list" | grep -iE '\.(rsdk|ani|gif|mp4|ogv|ogg)$' || true)
  if [ -n "$hits" ]; then echo "::error::game data in $f:"; echo "$hits"; bad=1; fi
  case "$f" in
    *.apk|*.zip) big=$(unzip -l "$f" | awk '$1+0 > 30000000 {print}') ;;
    *) big=$(tar -tvzf "$f" | awk '$3+0 > 30000000 {print}') ;;
  esac
  if [ -n "$big" ]; then echo "::error::member over 30 MB in $f:"; echo "$big"; bad=1; fi
  [ "$(stat -c %s "$f")" -lt 120000000 ] || { echo "::error::$f larger than 120 MB"; bad=1; }
  echo "guard: $f ok-so-far ($(printf '%s\n' "$list" | wc -l) entries)"
done
exit $bad
