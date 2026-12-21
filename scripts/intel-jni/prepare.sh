#!/bin/bash
# Build a standalone experimental runtime. Never modify a shared install.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
base="${1:?path to an extracted Intel release}"
out="${2:?new absolute output folder}"
[[ "$out" == /* && -x "$base/apksim" && -f "$base/demo.apk" && -f "$base/work/release" ]]
mkdir "$out"
mkdir "$out/engine"
cp -p "$base/"{apksim,LICENSE,NOTICE,THIRD-PARTY-NOTICES.md} "$out/engine/"
cp -R "$base/"{work,scripts} "$out/engine/"
"$here/../build-intel-loader.sh" "$out/engine/work/runtime/libelfloader.dylib"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
"$here/build.sh" "$tmp" "$base/demo.apk"
cp -p "$tmp/check.apk" "$here/preview" "$here/README.md" "$out/"
