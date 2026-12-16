#!/bin/sh
# Vic Engine Lite voice setup: Kokoro TTS (high-pitch af_heart).
# Downloads ~338 MB of models into voice/models/ (git-ignored) and creates
# voice/.venv with kokoro-onnx. Safe to re-run: existing files are verified
# by size and only missing/damaged ones are fetched.
set -e
cd "$(dirname "$0")"
mkdir -p models cache

fetch() {  # name url expected_bytes
  if [ -f "models/$1" ] && [ "$(wc -c < "models/$1")" -eq "$3" ]; then
    echo "✅ models/$1 already here"; return
  fi
  # reuse a shared Kokoro cache (e.g. Vic Engine's) instead of re-downloading
  if [ -f "$HOME/.cache/kokoro/$1" ] && [ "$(wc -c < "$HOME/.cache/kokoro/$1")" -eq "$3" ]; then
    cp "$HOME/.cache/kokoro/$1" "models/$1"; echo "✅ models/$1 copied from ~/.cache/kokoro"; return
  fi
  echo "⬇️  downloading $1 (~$3 bytes)..."
  curl -L --fail -o "models/$1.part" "$2"
  mv "models/$1.part" "models/$1"
  [ "$(wc -c < "models/$1")" -eq "$3" ] || { echo "❌ $1 wrong size"; exit 1; }
}
BASE=https://github.com/thewh1teagle/kokoro-onnx/releases/download/model-files-v1.0
fetch kokoro-v1.0.onnx "$BASE/kokoro-v1.0.onnx" 325532387
fetch voices-v1.0.bin  "$BASE/voices-v1.0.bin"  28214398

if [ ! -x .venv/bin/python ]; then
  python3 -m venv .venv
fi
.venv/bin/pip install -q -r requirements.txt
.venv/bin/python -c "import kokoro_onnx, soundfile, numpy; print('🎙️ Kokoro voice ready: af_heart speed=1.15 pitch=x1.18')"
