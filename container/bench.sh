#!/bin/sh
cd "$(dirname "$0")"
BIN=$(echo .browsers/chrome-headless-shell/linux-*/chrome-headless-shell-linux64/chrome-headless-shell)
echo "size:"; du -sh "$(dirname "$BIN")"
echo "startup+capture (3 runs):"
for i in 1 2 3; do
  S=$(date +%s%3N)
  ./launch.sh 'data:text/html,<canvas id=c width=500 height=900></canvas><script>let g=c.getContext("webgl");g.clearColor(0,0.8,0.2,1);g.clear(g.COLOR_BUFFER_BIT)</script>' /tmp/vic-bench.png >/dev/null 2>&1
  E=$(date +%s%3N); echo "run $i: $((E-S))ms"
done
