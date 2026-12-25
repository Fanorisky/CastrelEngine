# Android builds

Castrel builds a signed APK with one command. You need the Android SDK and Java, but no Android Studio project, Gradle or NDK.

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

| Field | Meaning | Default |
| --- | --- | --- |
| `id` | Unique app ID. It can never change after publishing | `org.castrel.NAME` |
| `label` | Name under the icon | Project name |
| `versionCode` | Whole number. Raise it for every update | 1 |
| `versionName` | Version shown to players | Project version |
| `icon` | Square PNG of 192 pixels or more | SDL logo |
| `orientation` | `"landscape"`, `"portrait"` or `"any"` | `"landscape"` |
| `permissions` | Android permissions, such as `"VIBRATE"` or `"INTERNET"` | None |
| `abis` | Processor types, such as `"arm64-v8a"` | All in the runtime |

## Make the game fit a phone

- Add [touch controls](/guide/touch), or design for one finger, which works as the mouse.
- Use the `"expand"` scale mode and the [safe area](/guide/window#keep-clear-of-the-notch) for different screen shapes.
- Decide what the [Back button](/guide/device#the-back-button) does.
- Pause when the player leaves. Castrel stops the game and sound by itself. Override [`pause`](/guide/game-loop#when-each-method-runs) to open a menu.
- Android draws with the phone's GPU through OpenGL ES 3. Test 3D scenes early, because phones are slower than computers.
- Android can discard graphics while the game is in the background. Castrel restores images and meshes. Draw [render targets](/guide/effects) that you fill only once again in `resume()`.

## Release

Create a key once and keep it safe. Without it you cannot update your game.

```sh
mkdir -p ~/keys
keytool -genkeypair -keystore ~/keys/demo.jks -alias demo \
  -keyalg RSA -keysize 4096 -validity 10000
```

Pass it through environment variables. Passwords do not belong in `rook.json` or in Git.

```sh
export CASTREL_ANDROID_KEYSTORE=$HOME/keys/demo.jks
export CASTREL_ANDROID_KEY_ALIAS=demo
export CASTREL_ANDROID_KEYSTORE_PASSWORD=...
rook build demo --target android --release
```

## Google Play

Google Play expects an `.aab` file. The [build script](https://github.com/Fanorisky/CastrelEngine/tree/main/android#building-from-source) of the source checkout creates it. It needs the NDK, Gradle and vcpkg, and it is also the way to build games with [plugins](/guide/plugins).

```sh
export CASTREL_APPLICATION_ID=com.example.demo
export CASTREL_GRADLE_TASK=bundleRelease
./android/build.sh path/to/demo
```

The script does not read the Android settings in `rook.json` or the key variables above. Set the version in `android/project/app/build.gradle` and add permissions to `android/project/app/src/main/AndroidManifest.xml` before you build. The script prints the path of the finished file. Sign that file before you upload it.

```sh
jarsigner -keystore ~/keys/demo.jks path/to/castrel-demo-arm64-v8a.aab demo
```

## Read the log

Errors appear in a dialog and in the system log.

```sh
adb logcat -s Castrel SDL/APP
```
