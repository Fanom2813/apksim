#!/bin/bash
# Build a standalone experimental runtime. Never modify a shared install.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
base="${1:?path to an extracted Intel release}"
out="${2:?new absolute output folder}"
[[ "$out" == /* && -x "$base/apksim" && -f "$base/demo.apk" && -f "$base/work/release" ]]
mkdir "$out"
mkdir "$out/engine"
cp -p "$here/../../apksim" "$base/"{demo.apk,LICENSE,NOTICE,THIRD-PARTY-NOTICES.md} "$out/engine/"
/bin/cp -Rc "$base/"{work,scripts} "$out/engine/" || cp -R "$base/"{work,scripts} "$out/engine/"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
sdk="${ANDROID_HOME:-${ANDROID_SDK_ROOT:-$HOME/Library/Android/sdk}}"
ndk="${ANDROID_NDK_HOME:-$sdk/ndk/28.2.13676358}"
bin="$ndk/toolchains/llvm/prebuilt/darwin-x86_64/bin"
"$here/build.sh" "$tmp" "$base/demo.apk" "$bin"
shift 2
python3 "$here/guard_table.py" "$bin/llvm-objdump" "$tmp/lib/x86_64/"lib{androidx.graphics.path,datastore_shared_counter,tlsfixture}.so "$@" > "$tmp/intel_guard_table.inc"
"$here/../build-intel-loader.sh" "$out/engine/work/runtime/libelfloader.dylib" "$tmp"
cp -p "$tmp/check.apk" "$here/preview" "$here/README.md" "$out/"
