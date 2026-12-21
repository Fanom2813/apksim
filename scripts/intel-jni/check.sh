#!/bin/bash
# Use a separate cache and data directory for each run. A crash, or a first
# frame that is just the Android error UI, must not count as a pass.
set -euo pipefail
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
APKSIM_PREVIEW_HOME="$tmp/state" "$1/preview" --headless --exit-after-first-frame "$1/check.apk" 2>&1 | tee "$tmp/log"
grep -Fq 'INTEL_JNI_OK answer=42 loads=1 registered=46 rejected=3 curves=2 counter=2 pixels=64 threads=8' "$tmp/log"
grep -Fq '[apksim] first-frame' "$tmp/log"
