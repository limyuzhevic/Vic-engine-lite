#!/bin/sh
# Usage: ./launch.sh <url-or-file> <out.png> [width] [height]
# Relative out.png is resolved against the caller's directory, not container/.
set -e
URL=${1:?url}; OUT=${2:-capture.png}; W=${3:-540}; H=${4:-960}
case "$W" in *[!0-9]*|'') echo "launch.sh: width must be a number" >&2; exit 1;; esac
case "$H" in *[!0-9]*|'') echo "launch.sh: height must be a number" >&2; exit 1;; esac
case "$OUT" in /*) ;; *) OUT="$PWD/$OUT";; esac
cd "$(dirname "$0")"
BIN=""
for b in .browsers/chrome-headless-shell/linux-*/chrome-headless-shell-linux64/chrome-headless-shell; do
  [ -x "$b" ] && { BIN=$b; break; }
done
[ -n "$BIN" ] || { echo "launch.sh: Chromium not installed — run: sh container/setup.sh" >&2; exit 1; }
mkdir -p "$(dirname "$OUT")"
if [ -n "$https_proxy" ]; then
  exec "$BIN" --proxy-server="$https_proxy" --no-sandbox --disable-dev-shm-usage \
    --disable-extensions --disable-background-networking --disable-sync \
    --no-first-run --mute-audio --use-angle=swiftshader \
    --enable-unsafe-swiftshader --window-size="$W,$H" \
    --screenshot="$OUT" --virtual-time-budget=8000 "$URL"
else
  exec "$BIN" --no-sandbox --disable-dev-shm-usage --disable-extensions \
    --disable-background-networking --disable-sync --no-first-run --mute-audio \
    --use-angle=swiftshader --enable-unsafe-swiftshader \
    --window-size="$W,$H" --screenshot="$OUT" --virtual-time-budget=8000 "$URL"
fi
