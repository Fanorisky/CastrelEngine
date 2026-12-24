# Castrel Engine Android Build

This directory contains the Android APK integration for running real Castrel Rook games (compiled to `.rbc` bytecode and executed on CastleVM + CastrelEngine + SDL3) on Android devices and emulators.

## Layout

- `CMakeLists.txt` — Native Android CMake root building SDL3, `castrel_platform`, CastleVM (`CastleVM::castle`), and `libmain.so`.
- `src/log_redirect.hpp` — Redirects `stdout` and `stderr` to logcat.
- `src/android_main.cpp` — SDL3 Android entry point (`SDL_main`), packaged asset staging, touch input wiring, and Android lifecycle event handling.
- `vcpkg.json` — Native Android dependency manifest (`libpng`, `libjpeg-turbo`, `freetype`, `nlohmann-json`, `libvorbis`).
- `project/` — Clean Gradle/Android manifest and resource templates (no build caches, JARs, or vendored SDL Java sources in git).
- `build.sh` — End-to-end build script that compiles a Rook game project to `.rbc` bytecode, stages its assets and SDL3 Android Java runtime under `/tmp/castrel-android-build`, and builds a debug APK.

## Input and Lifecycle Behavior

- **Touch input**
  - `SDL_HINT_TOUCH_MOUSE_EVENTS=1` maps primary finger touch directly to Castrel's pointer (`mouseX()`, `mouseY()`) and `"mouse1"` button edges, so all Castrel UI widgets (tabs, sliders, checkboxes, buttons, text fields) respond to touch taps and drags.
  - `game.touch` reports every finger, and `game.touchpad` provides on-screen buttons and sticks.
  - The on-screen keyboard opens when a `ui.TextInput` gains focus or the game calls `startTextInput()`.
  - The Back button leaves the game by default. After `input.trapBack(true)` it arrives as the `"back"` key.
- **Android lifecycle**
  - `SDL_HINT_ANDROID_BLOCK_ON_PAUSE=1` blocks the event loop and pauses SDL audio while backgrounded.
  - `SDL_EVENT_WILL_ENTER_BACKGROUND` / `SDL_EVENT_DID_ENTER_BACKGROUND` pause Castrel input/simulation (`Input::paused`), release held inputs, and clear active touch state.
  - SDL delivers these notifications directly to event watchers. The game thread applies them when it polls input. It waits for `SDL_EVENT_DID_ENTER_FOREGROUND` before resuming, discards time spent in the background and refreshes the window surface.
  - Castrel uses full-screen landscape mode. It skips presentation while paused and retries a missing surface on the next frame.
  - The software canvas is uploaded once per frame to an SDL texture that the GPU scales to the display. Castrel recreates the texture and its renderer when the surface resets, and scales on the CPU if no SDL renderer is available. The [scale mode](../docs/game.md#window-scaling) sets the black bars.
  - Defaults to Castrel's SDL software renderer (`CASTREL_ANDROID_RENDERER=software`) so Activity pause/resume surface recreation never invalidates GPU FBOs/textures.

## Audio Files

Android decodes Ogg Vorbis with libvorbisfile and reads WAV files directly. WAV files
can hold 8, 16, 24 or 32-bit PCM or 32 or 64-bit float samples. Convert ADPCM, A-law and
u-law files, which only the desktop accepts. Truncated files are rejected. Configure the
desktop build with `-DCASTREL_AUDIO_DECODER=vorbisfile` to test a game with this decoder.

## Errors and Logs

- A fatal runtime error opens a dialog with the message and Rook trace before the app closes. The dialog is shortened to fit the screen. The full text is in logcat.
- `stdout` and `stderr` go to logcat under the `Castrel` tag, with `stderr` at error priority. SDL messages keep the `SDL/APP` tag. Read both with `adb logcat -s Castrel SDL/APP`.
- Each launch copies the packaged assets to `castrel-app/assets` in internal storage and removes files that are no longer in the package. Saves are stored outside that directory and are kept.

## Building an APK

You need the following tools.
- Host `rook` compiler (built via desktop CastrelEngine CMake build)
- JDK 17, Android SDK (API 36), NDK (`30.0.16248370`) and CMake 3.31.6
- SDL3 source tree (`SDL3-3.4.22`)
- `vcpkg` with Android packages from `android/vcpkg.json`

Run `git submodule update --init --recursive` from a Git checkout. The
source tarball includes both dependency trees. Android reads CastleVM from
`deps/RookLang/deps/CastleVM` just like the desktop compiler. To override
the build, set `ROOK_COMPILER` and `CASTLEVM_SOURCE_ROOT` to matching versions.

Build the default Castrel Workshop APK from the repository root. Use
`arm64-android` with `arm64-v8a` for an ARM device or `x64-android` with
`x86_64` for a native x86-64 emulator.

```sh
export ANDROID_SDK_ROOT="$HOME/Android/Sdk"
export ANDROID_NDK_HOME="$ANDROID_SDK_ROOT/ndk/30.0.16248370"
export SDL3_SOURCE_ROOT="$HOME/SDL3-3.4.22"
export VCPKG_ROOT="$HOME/vcpkg"
export VCPKG_INSTALLED_DIR="$HOME/vcpkg-installed"
export CASTREL_ANDROID_ABI=arm64-v8a
"$VCPKG_ROOT/vcpkg" install --x-manifest-root="$PWD/android" \
  --triplet=arm64-android --x-install-root="$VCPKG_INSTALLED_DIR"
./android/build.sh
```

To build another project, pass its directory as the first argument.

```sh
./android/build.sh examples/moonkeep
```

The default Workshop APK is staged at
`/tmp/castrel-android-build/castrel-workshop-arm64-v8a.apk`.
Set `CASTREL_ANDROID_BUILD_DIR` to choose another directory. Before distributing
an APK, review the [Android third-party notices](../THIRD_PARTY_NOTICES.md#webwasm-and-android-target-build-dependencies)
and ship the applicable notices.

The script uses NDK `30.0.16248370` when it is installed. Otherwise it prints a
warning and uses the newest one. Set `CASTREL_NDK_VERSION` to choose a version.
Set `CASTREL_GRADLE_TASK=bundleRelease` to build an unsigned `.aab` for app stores.

## Verifying on the Android Emulator

Use an unlocked API 36 emulator, Python 3.9 or newer, Pillow and Android
platform-tools. Start an existing AVD whose CPU supports the APK. For example,
run this in a separate terminal with `ANDROID_SDK_ROOT` set.

```sh
"$ANDROID_SDK_ROOT/emulator/emulator" -avd castrel_api36 -port 5554 \
  -no-audio -no-boot-anim -gpu swiftshader_indirect -no-snapshot-save
```

Wait for the launcher to become responsive. Install Workshop and acknowledge
Android's first full-screen prompt if it appears. Use the serial shown by
`adb devices` for the intended emulator.

```sh
export PATH="$ANDROID_SDK_ROOT/platform-tools:$PATH"
export ANDROID_SERIAL=emulator-5554
adb install -r "${CASTREL_ANDROID_BUILD_DIR:-/tmp/castrel-android-build}/castrel-workshop-${CASTREL_ANDROID_ABI:-arm64-v8a}.apk"
adb shell am start -n org.castrel.workshop/org.libsdl.app.SDLActivity
python3 android/verify.py --out /tmp/castrel-android-check --cycles 3
```

The verifier restarts only Workshop. It checks that a tap changes the palette,
opens Home, returns to the same process and verifies that the selected palette
and moving preview survive. It checks another tap after the final resume.
PNG captures and the app's SDL log go to `--out`. Startup dialogs or an
unresponsive system can interrupt the test. Inspect the emulator and run the
test again when stable. Increase `--timeout` for slower emulators.
