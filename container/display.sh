#!/bin/sh
# Vic Container virtual display: Xvfb framebuffer for Chromium/WebGL.
# Usage:
#   ./display.sh start [WxH]   start Xvfb on :99 (default 1080x1920x24)
#   ./display.sh stop
#   ./display.sh run <cmd...>  run command with DISPLAY=:99 (auto-start)
#   ./display.sh capture <url> <out.png> [w] [h]
set -e
CALLER=$PWD
cd "$(dirname "$0")"
DISP=:99; PIDFILE=.xvfb.pid
# Returns 0 if Xvfb is running on $DISP, 1 if unavailable (headless fallback).
start() {
  SIZE=${1:-1080x1920x24}
  if [ -f "$PIDFILE" ]; then
    pid=$(cat "$PIDFILE" 2>/dev/null || true)
    if [ -n "$pid" ] && kill -0 "$pid" 2>/dev/null; then
      echo "Xvfb already running $DISP"; return 0
    fi
    rm -f "$PIDFILE"  # stale pidfile
  fi
  if command -v Xvfb >/dev/null; then
    Xvfb "$DISP" -screen 0 "$SIZE" -nolisten tcp +extension GLX +render -noreset >/tmp/vic-xvfb.log 2>&1 &
    pid=$!
    echo "$pid" > "$PIDFILE"; sleep 1
    if ! kill -0 "$pid" 2>/dev/null; then
      rm -f "$PIDFILE"
      echo "Xvfb failed to start (see /tmp/vic-xvfb.log) — headless fallback" >&2
      return 1
    fi
    echo "🖥️ Virtual display $DISP ($SIZE) pid $pid"
    return 0
  fi
  echo "Xvfb not found — falling back to Chromium headless virtual framebuffer (SwiftShader)"
  return 1
}
case "${1:-}" in
  start) start "$2" ;;
  stop)
    if [ -f "$PIDFILE" ]; then
      pid=$(cat "$PIDFILE" 2>/dev/null || true)
      # Only kill if that pid is still an Xvfb (pid reuse must not kill others).
      if [ -n "$pid" ] && kill -0 "$pid" 2>/dev/null; then
        if [ ! -r "/proc/$pid/cmdline" ] || tr '\0' ' ' < "/proc/$pid/cmdline" | grep -q Xvfb; then
          kill "$pid" 2>/dev/null || true
        else
          echo "display.sh: pid $pid is not Xvfb, not killing it" >&2
        fi
      fi
      rm -f "$PIDFILE"
    fi
    echo "display stopped" ;;
  run)
    shift; [ $# -gt 0 ] || { echo "usage: display.sh run <cmd...>" >&2; exit 1; }
    if start >/dev/null; then DISPLAY=$DISP; export DISPLAY; else unset DISPLAY; fi
    LIBGL_ALWAYS_SOFTWARE=1; export LIBGL_ALWAYS_SOFTWARE; exec "$@" ;;
  capture)
    shift; [ $# -gt 0 ] || { echo "usage: display.sh capture <url> <out.png>" >&2; exit 1; }
    # Relative out.png belongs to the caller's directory, not container/.
    if [ $# -ge 2 ]; then
      case "$2" in
        /*) ;;
        *) url=$1; out=$2; shift 2; set -- "$url" "$CALLER/$out" "$@" ;;
      esac
    fi
    if start >/dev/null; then DISPLAY=$DISP; export DISPLAY; else unset DISPLAY; fi
    LIBGL_ALWAYS_SOFTWARE=1; export LIBGL_ALWAYS_SOFTWARE; exec ./launch.sh "$@" ;;
  *) echo "usage: display.sh start|stop|run <cmd>|capture <url> <out.png>" >&2; exit 1 ;;
esac
