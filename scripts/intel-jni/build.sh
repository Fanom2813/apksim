#!/bin/bash
# Assemble a tiny debug APK for ApkSim without Gradle or an NDK download.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
sdk="${ANDROID_HOME:-${ANDROID_SDK_ROOT:-$HOME/Library/Android/sdk}}"
bt="$sdk/build-tools/${BUILD_TOOLS_VERSION:-35.0.0}"
platform="$sdk/platforms/android-35/android.jar"
out="${1:?absolute output folder}"
[[ "$out" == /* ]]
plugin="$here/../../testapks/composeapp/plugin/src/main"
mkdir -p "$out/classes" "$out/lib/x86_64"
javac --release 11 -cp "$platform" -d "$out/classes" "$here/MainActivity.java" "$here/BitmapFixture.java" \
  "$plugin/java/dev/apksim/plugin/PluginNative.java"
demo="${2:?path to the trusted demo APK}"
unzip -p "$demo" lib/x86_64/libandroidx.graphics.path.so > "$out/lib/x86_64/libandroidx.graphics.path.so"
cd "$out"
"$bt/d8" --min-api 29 --lib "$platform" classes/dev/apksim/*/*.class
"$bt/aapt2" link -I "$platform" --manifest "$here/AndroidManifest.xml" -o check.apk
cp "$plugin/jniLibs/x86_64/"lib{pluginfixture,onloadgrand}.so lib/x86_64/
cp "$here/../../testapks/composeapp/app/src/main/jniLibs/x86_64/"lib{missingfixture,bitmapfixture}.so lib/x86_64/
zip -q -0 check.apk classes.dex lib/x86_64/*.so
