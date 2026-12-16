# Vic Container 🐳

Real Chromium, only the parts Vic Engine Lite needs — **not** a rewrite.
Uses Google's official **chrome-headless-shell** (Chrome for Testing):
no UI, no tabs/extensions/sync, just the rendering engine for the
three.js preview and frame capture.

## Setup (one time, downloads ~110MB)
```sh
./setup.sh
```
Strips after download: all locales except en-US, hyphenation data,
symbol table. Result ~231MB vs ~460MB full Chromium, ~282MB unstripped shell.
Browser binary is git-ignored (`.browsers/`) — never committed.

## Capture
```sh
./launch.sh <url-or-file> <out.png> [width] [height]
./launch.sh file://$PWD/../preview/index.html preview.png 540 960
```
Flags baked in: headless, no sandbox (container/VM), SwiftShader WebGL
(`--use-angle=swiftshader --enable-unsafe-swiftshader`) so three.js
renders with no GPU, extensions/sync/background networking off.

## Benchmark
```sh
./bench.sh
```

## Virtual display
`./display.sh start|stop|run|capture` — Xvfb :99 1080x1920x24 GLX framebuffer, software GL; falls back to headless SwiftShader if Xvfb missing. Preview must be served over http (module CORS): `python3 -m http.server` then `./display.sh capture http://localhost:8000/preview/ out.png`.
