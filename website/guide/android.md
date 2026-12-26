# Android builds

Castrel builds a signed APK with one command. You need the Android SDK and Java, but no Android Studio project, Gradle or NDK. Only games with [Kotlin or Android libraries](/guide/android-java) use Gradle, which downloads itself.

New to phone games? [From an idea to Google Play](/guide/phone-game) builds a whole one step by step.

## Set up once

1. Install a JDK, version 17 or newer.
2. Install Google's [command-line tools](https://developer.android.com/studio#command-line-tools-only), and then these packages.

```sh
sdkmanager "platform-tools" "build-tools;36.0.0" "platforms;android-36"
rook doctor android
```

`doctor` lists what it found and prints one command that installs what is missing. Set `ANDROID_HOME` if your Android SDK is in an unusual folder.

::: tip
The downloads from the website include the Android runtime. A Castrel built from source does not, so [build it once](https://github.com/Fanorisky/CastrelEngine/tree/main/android#build-the-runtime) and set `CASTREL_ANDROID_RUNTIME` to its folder.
:::

## Play on a phone

Turn on **USB debugging** in the phone's developer options, connect it and run:

```sh
rook run demo --target android
```

The game is installed and started, and its output appears in your terminal. With several devices, add `-- --device SERIAL`. To return at once, add `-- --no-logs`.

Add `--watch` to change the game while you play. Saved code, images, sounds and shaders reach the phone within a second or two, and the game keeps its state.

```sh
rook run demo --target android --watch
```

As on a computer, some changes need a restart, such as a new class or function. The terminal tells you which. The phone can also be [connected over Wi-Fi](https://developer.android.com/tools/adb#connect-to-a-device-over-wi-fi).

`rook build demo --target android` only writes `demo/out/demo.apk`.

## Settings

```json
{
  "name": "demo",
  "version": "1.2.0",
  "entry": "src/main.rook",
  "platforms": {
    "android": {
      "id": "com.example.demo",
      "label": "My Game",
      "versionCode": 3,
      "icon": "icon.png",
      "orientation": "landscape",
      "permissions": ["VIBRATE"]
    }
  }
}
```

The [`rook.json` reference](/guide/manifest#android) lists every field, such as `iconBackground`, `abis` and `meta`.

## Make the game fit a phone

- Add [touch controls](/guide/touch), or design for one finger, which works as the mouse.
- Use the `"expand"` scale mode and the [safe area](/guide/window#keep-clear-of-the-notch) for different screen shapes.
- Decide what the [Back button](/guide/device#the-back-button) does.
- Pause when the player leaves. Castrel stops the game and sound by itself. Override [`pause`](/guide/game-loop#when-each-method-runs) to open a menu.
- Android draws with the phone's GPU through OpenGL ES 3. Test 3D scenes early, because phones are slower than computers.
- Android can discard graphics while the game is in the background. Castrel restores images and meshes. Draw [render targets](/guide/effects) that you fill only once again when [`gfx.restored()`](/guide/effects#render-to-a-texture) is `true`.

## Release

A release is signed with your own key. `rook build demo --target android --release` makes an APK, and adding `-o demo.aab` makes the bundle for Google Play. [Release on Google Play](/guide/android-release) goes through every step.

## Java and Kotlin

A [bridge](/guide/android-java) connects the game to Android code, for example for ads, purchases, sign-in, sharing and notifications.

## Machine code and plugins

Phones with a 64-bit processor compile the game while it runs, so most games need nothing more. `--native` compiles it on your computer instead. That helps on 32-bit phones, which otherwise interpret the code. It needs the NDK:

```sh
sdkmanager "ndk;30.0.16248370"
rook build demo --target android --native --release -o demo.aab
```

[Native plugins](/guide/plugins) are compiled in the same way. Add `--trust-plugins`, with or without `--native`, because their code runs with the rights of your game.

On a phone with a 64-bit processor, both ways are close. One run of three small tests on a phone with a PowerVR GE8320 took this long, in milliseconds:

| Test | Without `--native` | With `--native -O3` |
| --- | ---: | ---: |
| Function calls | 37 | 27 |
| Arrays | 120 | 133 |
| Objects | 7 | 4 |

Measure your own game before you decide.

## Read the log

Errors appear in a dialog and in the system log.

```sh
adb logcat -s Castrel SDL/APP
```
