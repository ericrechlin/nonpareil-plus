# Build toolchains: Android SDK, Emscripten, AVD

The toolchains live in `~/opt`, not `/tmp`, so a reboot or a crash cannot wipe
them (the 2026-11-16 crash did). Nothing in the repo hard-codes these paths:
the build scripts take `--sdk` or read `ANDROID_HOME`, and the web build reads
the shell environment `emsdk_env.sh` sets. The defaults below are what the
team uses.

| What | Where | Pin |
|---|---|---|
| Android SDK | `~/opt/np-android-sdk` (`ANDROID_HOME`) | platform android-35, build-tools 35.0.0, NDK 27.2.12479018 (android/app/build.gradle), CMake 3.22.1, platform-tools, emulator, system image `android-35;google_apis;x86_64` |
| Emscripten | `~/opt/np-emsdk` | 7.0.0, commit 777e6e5db7b4990bcaeb1b9998ed642cc84e6629 |
| AVD `np_test` | `~/opt/np-avd` (`ANDROID_AVD_HOME`) | Pixel, android-35 google_apis x86_64 |
| Gradle | `~/.gradle` (wrapper, 8.11.1) | android/gradle/wrapper/gradle-wrapper.properties |

Also needed from the system: JDK 21, Python 3, Node, CMake, Ninja.

## Environment

    export ANDROID_HOME=~/opt/np-android-sdk
    export ANDROID_AVD_HOME=~/opt/np-avd           # only to run the emulator
    source ~/opt/np-emsdk/emsdk_env.sh             # only for the web build

## Android SDK, exactly

    mkdir -p ~/opt/np-android-sdk/cmdline-tools && cd ~/opt
    curl -fo cl.zip https://dl.google.com/android/repository/commandlinetools-linux-14742923_latest.zip
    unzip -q cl.zip -d cl && mv cl/cmdline-tools ~/opt/np-android-sdk/cmdline-tools/latest && rm -rf cl cl.zip
    export ANDROID_HOME=~/opt/np-android-sdk
    SM=$ANDROID_HOME/cmdline-tools/latest/bin/sdkmanager
    yes | $SM --licenses
    $SM "platform-tools" "platforms;android-35" "build-tools;35.0.0" "ndk;27.2.12479018" \
        "cmake;3.22.1" "emulator" "system-images;android-35;google_apis;x86_64"

Build the debug APK (offline once the Gradle cache is warm):

    cd android && ./gradlew --offline -q assembleDebug
    # app/build/outputs/apk/debug/app-debug.apk

If Gradle says "SDK location not found", `ANDROID_HOME` is not exported.
Use `clean assembleDebug` for true APK sizes.

## AVD (not started by the setup)

    export ANDROID_AVD_HOME=~/opt/np-avd; mkdir -p $ANDROID_AVD_HOME
    echo no | $ANDROID_HOME/cmdline-tools/latest/bin/avdmanager create avd -n np_test \
        -k "system-images;android-35;google_apis;x86_64" -d pixel

Start it only with `ANDROID_AVD_HOME` set: `$ANDROID_HOME/emulator/emulator -avd np_test`.
(`/dev/kvm` must be present.) Gate runs that name emulator-5580 pass `-port 5580`.

## Emscripten, exactly

    mkdir -p ~/opt && git clone https://github.com/emscripten-core/emsdk.git ~/opt/np-emsdk
    cd ~/opt/np-emsdk && ./emsdk install 7.0.0 && ./emsdk activate 7.0.0
    source ~/opt/np-emsdk/emsdk_env.sh
    emcmake cmake -S . -B build/wasm -G Ninja -DNP_FETCH_XML=ON -DNP_SMALL_BUILD=ON
    cmake --build build/wasm

Delete an old `build/wasm` first if it was configured against another SDK
path: its CMake cache keeps the old `Emscripten.cmake` path and fails.

## Verified 2026-11-16

`gradlew --offline -q assembleDebug` built the APK and `emcmake`/`cmake --build`
built `nonpareil_js.wasm` against these installs.

## Older records

The release-candidate and frozen-artifact records under `doc/native/` and
`doc/native/evidence/` still name `/tmp/np-android-sdk` and `/tmp/np-emsdk`.
They are records of what was run; read them with `~/opt/` in place of `/tmp/`.
