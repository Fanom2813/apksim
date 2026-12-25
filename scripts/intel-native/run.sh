#!/bin/bash
# The Intel Mac's full Android loader and C library shim (native/) against NDK-built C++: libc++_shared.so and a
# fixture library with exceptions, threads, thread-locals, static initializers and a stack guard in every function.
# No JVM, no app. Needs the Android NDK (ANDROID_NDK_HOME) on an Intel Mac.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
root="$here/../.."
[[ "$(uname -s)-$(uname -m)" == Darwin-x86_64 ]] || { echo "intel-native: an Intel Mac only" >&2; exit 1; }
ndk="${ANDROID_NDK_HOME:?set ANDROID_NDK_HOME}"
bin="$ndk/toolchains/llvm/prebuilt/darwin-x86_64/bin"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
"$bin/x86_64-linux-android26-clang++" -shared -fPIC -O2 -fstack-protector-all -std=c++17 -stdlib=libc++ \
  "$here/fixture.cpp" -o "$tmp/libfixture.so" -static-libstdc++ 2>/dev/null || true
if [[ ! -f "$tmp/libfixture.so" ]]; then
  "$bin/x86_64-linux-android26-clang++" -shared -fPIC -O2 -fstack-protector-all -std=c++17 "$here/fixture.cpp" -o "$tmp/libfixture.so"
fi
"$bin/x86_64-linux-android30-clang++" -shared -fPIC -O2 -fstack-protector-all -std=c++17 "$here/modern.cpp" -o "$tmp/libmodern.so"
"$bin/llvm-nm" -D -u "$tmp/libmodern.so" | grep __tls_get_addr  # what it is for: not the compiler's emulated ones
# A real Go library, where there is a Go to build it.
if command -v go >/dev/null; then
  (cd "$here" && GO111MODULE=off CGO_ENABLED=1 GOOS=android GOARCH=amd64 CC="$bin/x86_64-linux-android26-clang" \
    go build -buildmode=c-shared -o "$tmp/libgofixture.so" gofixture.go)
else
  echo "skipped: the Go library (no go on the PATH)"
fi
cp "$root"/testapks/composeapp/app/src/main/jniLibs/x86_64/libunwind{runtime,fixture}.so "$tmp/"
# The shared C++ runtime, as the apps that need it ship it.
shared="$(find "$ndk" -name libc++_shared.so -path '*x86_64-linux-android*' | head -1)"
cp "$shared" "$tmp/"
"$bin/llvm-readelf" -d "$tmp/libfixture.so" | grep NEEDED || true
jdk="${JAVA_HOME:-$(/usr/libexec/java_home)}"
# The sources scripts/build-native.sh links into libelfloader.dylib on an Intel Mac.
src=(elfloader aaudio bionic bionic_common bionic_signals bionic_libc bionic_fts bionic_sys bionic_wchar bionic_net
  bionic_events bionic_inotify jnigraphics nativegl msaaresolve externaltex hwbuffer assets alooper atrace sharedmem
  crashnotes nativeactivity bionic_x86 rawsyscalls)
objs=()
for s in "${src[@]}"; do objs+=("$root/native/$s.c"); done
clang -O1 -g -DAPKSIM_INTEL_JNI -DAPKSIM_X86_SCAN -Wno-deprecated-declarations -I"$jdk/include" -I"$jdk/include/darwin" \
  -I"$root/native" "${objs[@]}" "$root/native/linux/jnibridge_linux.c" "$here/harness.c" -o "$tmp/harness" \
  -framework AudioToolbox -L"$jdk/lib/server" -ljvm -Wl,-rpath,"$jdk/lib/server"
cd "$tmp"
./harness "$tmp"
