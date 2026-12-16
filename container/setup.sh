#!/bin/sh
# Vic Container setup: official Chromium headless shell, stripped to needed parts.
set -e
cd "$(dirname "$0")"
find_bin() {
  for b in .browsers/chrome-headless-shell/linux-*/chrome-headless-shell-linux64/chrome-headless-shell; do
    [ -x "$b" ] && { echo "$b"; return; }
  done
}
BIN=$(find_bin)
if [ -z "$BIN" ]; then
  npx -y @puppeteer/browsers install chrome-headless-shell@stable --path .browsers
  BIN=$(find_bin)
fi
[ -n "$BIN" ] || { echo "setup.sh: Chromium install failed (no chrome-headless-shell found)" >&2; exit 1; }
DIR=$(dirname "$BIN")
# Strip: keep en-US locale only, drop hyphenation, deps lists
[ -d "$DIR/locales" ] && find "$DIR/locales" -type f ! -name 'en-US.pak' -delete
rm -rf "$DIR/hyphen-data" "$DIR/deb.deps" "$DIR/rpm.deps"
strip "$BIN" 2>/dev/null || true
echo "Vic Container ready:"; du -sh "$DIR"; "$BIN" --version
