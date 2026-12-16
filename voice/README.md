# 🎙️ voice/ — Kokoro TTS (high-pitch)

Real voice for Vic Engine Lite, replacing the blip synth. Default:
**`af_heart` at speed 1.15, pitch-shifted up ×1.18** — the bright Vic voice.

## Setup (once)
```sh
sh voice/setup.sh
```
Downloads the Kokoro models (~338 MB) into `voice/models/` and creates
`voice/.venv/` with `kokoro-onnx`. Models, venv and the per-line audio cache
(`voice/cache/`) are **git-ignored** — never committed. Re-running setup
verifies sizes and only fetches what's missing (a shared `~/.cache/kokoro`
is reused when present).

## Use
Rendering uses Kokoro automatically once set up (falls back to blips with a
warning if not):
```sh
./build/vic-lite render examples/10sec-demo.json --out out/demo.mp4
./build/vic-lite render examples/demo.json --voice blip          # old blips
./build/vic-lite render examples/demo.json --voice-name af_bella --voice-speed 1.1 --voice-pitch 1.25
./build/vic-lite voice check                                     # is Kokoro ready?
./build/vic-lite voice say "In this town, saying banana makes everyone jump!" out/line.wav
```

## How it syncs
`voice/kokoro_tts.py` speaks each script line, pads it to a slot of
`max(estimated duration, real voice + 0.35s)`, and writes a timing JSON.
The renderer feeds those slot durations back into the script (line `dur`
override), so captions, jump/rule logic and the voice all stay in sync —
the video gets a little longer if a line needs more room, never cut off.
Per-line audio is cached by text+voice+speed in `voice/cache/`, so
re-renders only synthesize changed lines.
