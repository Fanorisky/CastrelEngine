# Castrel Engine Android Build

This directory contains the Android APK integration for running real Castrel Rook games (compiled to `.rbc` bytecode and executed on CastleVM + CastrelEngine + SDL3) on Android devices and emulators.

## Layout

- `CMakeLists.txt` — Native Android CMake root building SDL3, `castrel_platform`, CastleVM (`CastleVM::castle`), and `libmain.so`.
- `src/android_main.cpp` — SDL3 Android entry point (`SDL_main`), packaged asset staging, touch input wiring, and Android lifecycle event handling.
- `vcpkg.json` — Native Android dependency manifest (`libpng`, `libjpeg-turbo`, `freetype`, `nlohmann-json`, `libsndfile`).
- `project/` — Clean Gradle/Android manifest and resource templates (no build caches, JARs, or vendored SDL Java sources in git).
- `build.sh` — End-to-end build script that compiles a Rook game project to `.rbc` bytecode, stages its assets and SDL3 Android Java runtime under `/tmp/castrel-android-build`, and builds a debug APK.

## Input and Lifecycle Behavior

- **Touch input**:
  - `SDL_HINT_TOUCH_MOUSE_EVENTS=1` maps primary finger touch directly to Castrel's pointer (`mouseX()`, `mouseY()`) and `"mouse1"` button edges, so all Castrel UI widgets (tabs, sliders, checkboxes, buttons, text fields) respond to touch taps and drags.
  - A two-finger touch triggers a synthetic `"space"` key event (e.g., triggering the pulse action in Castrel Workshop from anywhere on screen).
- **Android lifecycle safety**:
  - `SDL_HINT_ANDROID_BLOCK_ON_PAUSE=1` blocks the event loop and pauses SDL audio while backgrounded.
  - `SDL_EVENT_WILL_ENTER_BACKGROUND` / `SDL_EVENT_DID_ENTER_BACKGROUND` pause Castrel input/simulation (`Input::paused`), release held inputs, and clear active touch state.
  - `SDL_EVENT_WILL_ENTER_FOREGROUND` / `SDL_EVENT_DID_ENTER_FOREGROUND` resume simulation cleanly without large frame-delta spikes.
  - `src/runtime/platform.cpp` skips presenting while paused or when Android's window surface is transiently unavailable during background/foreground transitions.
  - Defaults to Castrel's SDL software renderer (`CASTREL_ANDROID_RENDERER=software`) so Activity pause/resume surface recreation never invalidates GPU FBOs/textures.

## Building an APK

Prerequisites:
- Host `rook` compiler (built via desktop CastrelEngine CMake build)
- Android SDK (API 36) + NDK (`30.0.16248370`)
- SDL3 source tree (`SDL3-3.4.22`)
- `vcpkg` with prebuilt Android packages from `android/vcpkg.json` (e.g. `arm64-android` or `x64-android`)

Run `git submodule update --init --recursive` from a Git checkout. The
source tarball includes both dependency trees. Android reads CastleVM from
`deps/RookLang/deps/CastleVM` just like the desktop compiler. To override
the build, set `ROOK_COMPILER` and `CASTLEVM_SOURCE_ROOT` to matching versions.

Build the default Castrel Workshop APK from the repository root.

```sh
export ANDROID_SDK_ROOT="$HOME/Android/Sdk"
export SDL3_SOURCE_ROOT="$HOME/SDL3-3.4.22"
export VCPKG_ROOT="$HOME/vcpkg"
export VCPKG_INSTALLED_DIR="$HOME/vcpkg-installed"
./android/build.sh
```

Or build another Castrel Rook project or ABI:

```sh
CASTREL_ANDROID_ABI=arm64-v8a ./android/build.sh examples/workshop
```

The APK is staged out-of-tree at `/tmp/castrel-android-build/castrel-workshop-arm64-v8a.apk`, keeping the git working tree clean.

## Verifying on the Android Emulator

Start an Android API 36 emulator (using SwiftShader software GL when headless):

```sh
ANDROID_SDK_ROOT=/root/.cache/castrel-toolchains/android-sdk \
ANDROID_AVD_HOME=/root/.cache/castrel-toolchains/android-user/avd \
"$ANDROID_SDK_ROOT/emulator/emulator" -avd castrel_api36 \
  -no-window -no-audio -no-boot-anim -gpu swiftshader_indirect -no-snapshot-save
```

Wait for boot, install, launch, exercise touch + lifecycle, and capture a screenshot:

```sh
adb wait-for-device
adb install -r /tmp/castrel-android-build/castrel-workshop-arm64-v8a.apk
adb shell am start -n org.castrel.workshop/org.libsdl.app.SDLActivity
adb logcat -d -s SDL:I SDL/APP:I
adb exec-out screencap -p > castrel-android.png
```
