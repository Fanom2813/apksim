#!/bin/bash
# Launches one APK headless from this checkout, waits, reports what the app did and saves a screenshot and the log.
#   scripts/intel-app-check.sh APK OUTDIR [SECONDS]
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
apk="$1" out="$2" wait_s="${3:-25}"
mkdir -p "$out" "$ROOT/work/tmp"
port=7431
export APKSIM_STANDBY=0
"$ROOT/apksim" --headless --control $port "$apk" > "$out/launch.log" 2>&1 &
pid=$!
for i in $(seq 1 60); do
  python3 "$ROOT/scripts/drive.py" $port ping > /dev/null 2>&1 && break
  kill -0 $pid 2>/dev/null || break
  sleep 1
done
if kill -0 $pid 2>/dev/null; then
  python3 "$ROOT/scripts/drive.py" $port "wait ${wait_s}000" ping activity frames fps compat "nodes" "shot $ROOT/work/tmp/intel-app-shot.png" > "$out/drive.log" 2>&1
  cp "$ROOT/work/tmp/intel-app-shot.png" "$out/screen.png" 2>/dev/null
  python3 "$ROOT/scripts/drive.py" $port quit > /dev/null 2>&1
  wait $pid 2>/dev/null
  echo "RUNNING: the app was still alive after ${wait_s}s"
else
  wait $pid 2>/dev/null
  echo "EXITED: $? (the app ended before it answered)"
fi
echo "--- launch log"; tail -60 "$out/launch.log"
echo "--- drive log"; cat "$out/drive.log" 2>/dev/null | head -60
