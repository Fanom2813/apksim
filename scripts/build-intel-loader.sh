#!/bin/bash
# Experimental. Build into an isolated runtime for trusted test libraries only.
set -euo pipefail
cd "$(dirname "$0")/.."
[[ "$(uname -s)-$(uname -m)" == Darwin-x86_64 ]]
jdk="${JDK:-$(/usr/libexec/java_home)}"
out="${1:?pass an absolute path for the output dylib}"
[[ "$out" == /* ]]
inc="${2:?directory containing intel_guard_table.inc}"
clang -I"$inc" -O2 -DAPKSIM_INTEL_JNI -dynamiclib -I"$jdk/include" -I"$jdk/include/darwin" \
  native/elfloader.c native/bionic_macos_x86.c native/linux/jnibridge_linux.c \
  native/jnigraphics.c native/nativegl.c native/msaaresolve.c native/externaltex.c native/hwbuffer.c native/assets.c native/alooper.c native/atrace.c -o "$out"
