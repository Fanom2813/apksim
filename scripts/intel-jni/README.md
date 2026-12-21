# ApkSim JNI preview for Intel Macs

Use only APKs and native libraries you trust. Native code runs inside the simulator process. The preview is an experiment with limited Android system support. It has its own data folder and does not change Finder associations.

Run `./preview` from the extracted preview folder to see the bundled check. Run `./preview /absolute/path/to/app.apk` to try a trusted APK containing x86_64 libraries.

The check exercises Java calls to exported and registered Android methods, a dependency, repeated loads, error recovery and eight threads editing one bitmap. It expects the bundled AndroidX Graphics Path library to be refused. Android thread-local storage, raw Linux system calls, arbitrary pthread attributes, native networking, native EGL, and ARM translation are outside this preview. Other libraries can still crash the process.

## Reproducing the check from the fork

Use an Intel Mac with Xcode command line tools, a JDK, Android SDK platform 35 and build tools 35.0.0. Set ANDROID_HOME if the SDK is outside the standard location. Pass an extracted release containing demo.apk and a fresh output directory.

```bash
scripts/intel-jni/prepare.sh /usr/local/lib/apksim "$PWD/work/jni-preview"
scripts/intel-jni/check.sh "$PWD/work/jni-preview"
```
