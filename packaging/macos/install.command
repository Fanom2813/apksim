#!/bin/bash
# Run from a freshly extracted release as a Mac administrator.
set -euo pipefail
cd "$(dirname "$0")"
app=/Applications/ApkSim.app
runtime=/usr/local/lib/apksim
bin=/usr/local/bin/apksim
for path in "$app" "$runtime" "$bin"; do
  if [[ -e "$path" || -L "$path" ]]; then
    echo "Existing installation at $path. Leaving it unchanged."
    exit 1
  fi
done
codesign --verify ApkSim.app
test -x apksim && test -f work/release || exit 1
mkdir -p /usr/local/{lib,bin}
mkdir "$runtime"
cp -p apksim demo.apk LICENSE NOTICE THIRD-PARTY-NOTICES.md "$runtime/"
ditto work "$runtime/work"
ditto scripts "$runtime/scripts"
ln -s "$runtime/apksim" "$bin"
ditto ApkSim.app "$app"
/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister -f "$app"
echo "Installed ApkSim in Applications. Open it to choose an APK."
if [[ "${1:-}" == --default ]]; then swift register.swift; fi
