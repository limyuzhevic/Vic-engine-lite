#!/bin/sh
# Usage: ./launch.sh <url-or-file> <out.png> [width] [height]
set -e
cd "$(dirname "$0")"
BIN=$(echo .browsers/chrome-headless-shell/linux-*/chrome-headless-shell-linux64/chrome-headless-shell)
URL=${1:?url}; OUT=${2:-capture.png}; W=${3:-540}; H=${4:-960}
PROXY=""; [ -n "$https_proxy" ] && PROXY="--proxy-server=$https_proxy"
exec "$BIN" $PROXY --no-sandbox --disable-dev-shm-usage --disable-extensions \
  --disable-background-networking --disable-sync --no-first-run --mute-audio \
  --use-angle=swiftshader --enable-unsafe-swiftshader \
  --window-size="$W,$H" --screenshot="$OUT" --virtual-time-budget=8000 "$URL"
