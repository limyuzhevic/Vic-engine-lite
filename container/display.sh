#!/bin/sh
# Vic Container virtual display: Xvfb framebuffer for Chromium/WebGL.
# Usage:
#   ./display.sh start [WxH]   start Xvfb on :99 (default 1080x1920x24)
#   ./display.sh stop
#   ./display.sh run <cmd...>  run command with DISPLAY=:99 (auto-start)
#   ./display.sh capture <url> <out.png> [w] [h]
set -e
cd "$(dirname "$0")"
DISP=:99; PIDFILE=.xvfb.pid; SIZE=${2:-1080x1920x24}
start() {
  if [ -f "$PIDFILE" ] && kill -0 "$(cat "$PIDFILE")" 2>/dev/null; then echo "Xvfb already running $DISP"; return; fi
  if command -v Xvfb >/dev/null; then
    Xvfb "$DISP" -screen 0 "$SIZE" -nolisten tcp +extension GLX +render -noreset >/tmp/vic-xvfb.log 2>&1 &
    echo $! > "$PIDFILE"; sleep 1
    echo "🖥️ Virtual display $DISP ($SIZE) pid $(cat "$PIDFILE")"
  else
    echo "Xvfb not found — falling back to Chromium headless virtual framebuffer (SwiftShader)"; : > "$PIDFILE"
  fi
}
case "$1" in
  start) start ;;
  stop) [ -f "$PIDFILE" ] && kill "$(cat "$PIDFILE")" 2>/dev/null; rm -f "$PIDFILE"; echo "display stopped" ;;
  run) start >/dev/null; shift; DISPLAY=$DISP LIBGL_ALWAYS_SOFTWARE=1 exec "$@" ;;
  capture) start >/dev/null; shift; DISPLAY=$DISP LIBGL_ALWAYS_SOFTWARE=1 exec ./launch.sh "$@" ;;
  *) echo "usage: display.sh start|stop|run <cmd>|capture <url> <out.png>"; exit 1 ;;
esac
