# Android builds

Castrel builds a signed APK with one command. You need the Android SDK and Java, but no Android Studio project, Gradle or NDK. Only games with [Kotlin or Android libraries](#java-and-kotlin) use Gradle, which downloads itself.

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

| Field | Meaning | Default |
| --- | --- | --- |
| `id` | Unique app ID. It can never change after publishing | `org.castrel.NAME` |
| `label` | Name under the icon | Project name |
| `versionCode` | Whole number. Raise it for every update | 1 |
| `versionName` | Version shown to players | Project version |
| `icon` | Square PNG of 192 pixels or more | SDL logo |
| `iconBackground` | Color such as `"#1a1a2e"` behind the icon. Launchers then cut it into their own shape | None |
| `meta` | Names and values for `<meta-data>` in the manifest, as some libraries ask for | None |
| `orientation` | `"landscape"`, `"portrait"` or `"any"` | `"landscape"` |
| `permissions` | Android permissions, such as `"VIBRATE"` or `"INTERNET"` | None |
| `bridges`, `dependencies` | [Java and Kotlin](#java-and-kotlin) | None |
| `abis` | Processor types, such as `"arm64-v8a"` | All in the runtime |

## Make the game fit a phone

- Add [touch controls](/guide/touch), or design for one finger, which works as the mouse.
- Use the `"expand"` scale mode and the [safe area](/guide/window#keep-clear-of-the-notch) for different screen shapes.
- Decide what the [Back button](/guide/device#the-back-button) does.
- Pause when the player leaves. Castrel stops the game and sound by itself. Override [`pause`](/guide/game-loop#when-each-method-runs) to open a menu.
- Android draws with the phone's GPU through OpenGL ES 3. Test 3D scenes early, because phones are slower than computers.
- Android can discard graphics while the game is in the background. Castrel restores images and meshes. Draw [render targets](/guide/effects) that you fill only once again when [`gfx.restored()`](/guide/effects#render-to-a-texture) is `true`.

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

Google Play expects an `.aab` file. Give the output that ending, and use the same key.

```sh
rook build demo --target android --release -o demo.aab
```

Raise `versionCode` for every upload. Phones only download the libraries for their own processor.

## Java and Kotlin

Ads, purchases and sign-in come as Android libraries. A bridge connects them to the game with short texts. Write a class in the game's `android/java` folder:

```java
// android/java/com/example/demo/Phone.java
package com.example.demo;

import android.content.Intent;
import org.castrel.CastrelBridge;

public class Phone extends CastrelBridge {
    @Override
    public void call(String name, String data) {
        if (!name.equals("share")) return;
        Intent intent = new Intent(Intent.ACTION_SEND).setType("text/plain");
        intent.putExtra(Intent.EXTRA_TEXT, data);
        activity().startActivityForResult(Intent.createChooser(intent, null), 1);
    }

    @Override
    public void onActivityResult(int request, int result, Intent data) {
        if (request == 1) send("share closed");
    }
}
```

Name it in `rook.json`:

```json
"platforms": { "android": { "bridges": { "phone": "com.example.demo.Phone" } } }
```

The game calls it and reads the answers:

```rook
import game
import game.android as android

class Share extends App {
    var note: String = "S TO SHARE"

    override fn update(dt: Float) {
        if pressed("s") && !android.call("phone", "share", "I won!") { this.note = "NOT HERE" }
        for message in android.messages("phone") { this.note = message }
    }

    override fn draw() {
        clear(0x171633)
        text(this.note, 20, 80, 0xffffff, 2)
    }
}

fn main() { run(Share(), 320, 180, "Share", 3) }
```

- `call` returns at once, and Android runs it soon after on its main thread. Without the bridge, as on a computer, it does nothing and returns `false`. `android.available("phone")` tells whether it is there.
- `send` works from any thread. Messages wait until the game reads them, also while it is in the background.
- Override `onCreate`, `onStart`, `onResume`, `onPause`, `onStop`, `onDestroy`, `onNewIntent`, `onActivityResult` or `onRequestPermissionsResult` as needed. `activity()` is the Android activity.
- In a [replay](/guide/testing#touch-and-other-input), `message=phone:share%20closed` stands in for the phone, so that you can test rewards on a computer.

The [bridge example](https://github.com/Fanorisky/CastrelEngine/tree/main/examples/bridge) shares text and shows a notification.

### What goes in the android folder

| Files | How the game is built |
| --- | --- |
| `java/**/*.java`, `libs/*.jar` | As before, without Gradle |
| `kotlin/**/*.kt`, `libs/*.aar`, `res/`, `AndroidManifest.xml` or `dependencies` in `rook.json` | With Gradle |

The commands stay the same. Gradle downloads itself and the libraries on the first build, which takes a few minutes. The NDK is never needed.

```json
"platforms": {
  "android": {
    "meta": { "com.google.android.gms.ads.APPLICATION_ID": "ca-app-pub-0000000000000000~0000000000" },
    "dependencies": ["com.google.android.gms:play-services-ads:24.0.0"]
  }
}
```

Android merges your `AndroidManifest.xml` into the one of the game, so it only holds what you add.

To continue in Android Studio, write the whole project to a new folder:

```sh
rook build demo --target android -- --project demo-studio
```

## Machine code and plugins

Phones with a 64-bit processor compile the game while it runs, so most games need nothing more. `--native` compiles it on your computer instead. That helps on 32-bit phones, which otherwise interpret the code. It needs the NDK:

```sh
sdkmanager "ndk;30.0.16248370"
rook build demo --target android --native --release -o demo.aab
```

[Native plugins](/guide/plugins) are compiled in the same way. Add `--trust-plugins`, with or without `--native`, because their code runs with the rights of your game.

## Read the log

Errors appear in a dialog and in the system log.

```sh
adb logcat -s Castrel SDL/APP
```
