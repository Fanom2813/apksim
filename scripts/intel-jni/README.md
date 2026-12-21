# ApkSim JNI preview for Intel Macs

Use only APKs and native libraries you trust. Native code runs inside the simulator process. The preview is an experiment with limited Android system support. It has its own data folder and does not change Finder associations.

Extract the preview under `~/Applications`. Keep the engine and APK outside Documents and Desktop, which the macOS sandbox restricts. Run `./preview` from the extracted preview folder to see the bundled check. Run `./preview /absolute/path/to/app.apk` to try a trusted APK containing x86_64 libraries.

For faster repeat launches, run `./preview --train` once. This uses the bundled test APK and builds a local framework cache. The preview disables automatic training and standby processes.

The check exercises Java calls to exported and registered Android methods, a dependency, repeated loads, error recovery and eight threads editing one bitmap. It also calls the original x86_64 AndroidX Graphics Path 1.0.1 conic converter and DataStore 1.3.0 shared counter through minimal JNI declarations. The test verifies the curve endpoints and midpoint, then checks that two file mappings share counter updates. It does not test the full Kotlin APIs or the pre-API-34 path iterator.

A new NDK test library verifies independent thread-local values on the main thread and eight workers. The loader supports within-module dynamic TLS with ordinary alignment. Cross-module TLS, arbitrary thread attributes, Linux system calls, native networking, native EGL and ARM translation are outside this preview. Other libraries can still crash the process.

The build uses the Android NDK to identify supported stack guard reads in trusted libraries. The engine checks the digest and translates the addresses once per library load, retaining stack checks against a read-only random guard. A different binary of the same size is refused. The separate DataStore file adapter still requires its reviewed binary. No decoder runs inside the app.

## Reproducing the check from the fork

Use an Intel Mac with Xcode command line tools, a JDK, Android SDK platform 35 and build tools 35.0.0 and Android NDK 28.2.13676358 (or set ANDROID_NDK_HOME). Set ANDROID_HOME if the SDK is outside the standard location. Pass an extracted release containing demo.apk and a fresh output directory.

```bash
scripts/intel-jni/prepare.sh /usr/local/lib/apksim "$HOME/Applications/ApkSim-Preview"
scripts/intel-jni/check.sh "$HOME/Applications/ApkSim-Preview"
```

You can append paths to additional reviewed x86_64 shared libraries to the prepare command. This indexes their supported guard reads during the build. Their Android imports still need implementations. Include only trusted files with the supported instruction forms.
