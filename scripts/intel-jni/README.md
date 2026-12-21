# ApkSim JNI preview for Intel Macs

Use only APKs and native libraries you trust. Native code runs inside the simulator process. The preview is an experiment with limited Android system support. It has its own data folder and does not change Finder associations.

Run `./preview` from the extracted preview folder to see the bundled check. Run `./preview /absolute/path/to/app.apk` to try a trusted APK containing x86_64 libraries.

The check exercises Java calls to exported and registered Android methods, a dependency, repeated loads, error recovery and eight threads editing one bitmap. It also calls the original x86_64 AndroidX Graphics Path 1.0.1 conic converter and DataStore 1.3.0 shared counter through minimal JNI declarations. The test verifies the curve endpoints and midpoint, then checks that two file mappings share counter updates. It does not test the full Kotlin APIs or the pre-API-34 path iterator.

The loader recognizes the exact two libraries from the demo APK by digest. For those builds only, the Android stack guard reads use the same read-only random guard scheme as the Apple Silicon loader. A third test verifies that a same-size copy with different metadata is refused. General Android thread-local storage, raw Linux system calls, arbitrary pthread attributes, native networking, native EGL, and ARM translation are outside this preview. Other libraries can still crash the process.

## Reproducing the check from the fork

Use an Intel Mac with Xcode command line tools, a JDK, Android SDK platform 35 and build tools 35.0.0. Set ANDROID_HOME if the SDK is outside the standard location. Pass an extracted release containing demo.apk and a fresh output directory.

```bash
scripts/intel-jni/prepare.sh /usr/local/lib/apksim "$PWD/work/jni-preview"
scripts/intel-jni/check.sh "$PWD/work/jni-preview"
```
