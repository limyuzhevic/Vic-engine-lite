#!/bin/sh
# Vic Container setup: official Chromium headless shell, stripped to needed parts.
set -e
cd "$(dirname "$0")"
if [ ! -x .browsers/chrome-headless-shell/linux-*/chrome-headless-shell-linux64/chrome-headless-shell ]; then
  npx -y @puppeteer/browsers install chrome-headless-shell@stable --path .browsers
fi
DIR=$(echo .browsers/chrome-headless-shell/linux-*/chrome-headless-shell-linux64)
# Strip: keep en-US locale only, drop hyphenation, deps lists
find "$DIR/locales" -type f ! -name 'en-US.pak' -delete
rm -rf "$DIR/hyphen-data" "$DIR/deb.deps" "$DIR/rpm.deps"
strip "$DIR/chrome-headless-shell" 2>/dev/null || true
echo "Vic Container ready:"; du -sh "$DIR"; "$DIR/chrome-headless-shell" --version
