# Java and Kotlin

Ads, purchases and sign-in come as Android libraries. A bridge connects them to the game with short texts. On a computer and on the web, the same game runs without it.

## Your first bridge

Write a class in the game's `android/java` folder:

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

## What goes in the android folder

| Files | How the game is built |
| --- | --- |
| `java/**/*.java`, `libs/*.jar` | As before, without Gradle |
| `kotlin/**/*.kt`, `libs/*.aar`, `res/`, `AndroidManifest.xml` or `dependencies` in `rook.json` | With Gradle |

The commands stay the same. Gradle downloads itself and the libraries on the first build, which takes a few minutes. It does not need the NDK.

Android merges your `AndroidManifest.xml` into the one of the game, so it only holds what you add.

## A rewarded video

This example gives coins to players who watch a video from Google's AdMob. The IDs are the ones that Google offers for tests.

```json
"platforms": {
  "android": {
    "permissions": ["INTERNET"],
    "bridges": { "ads": "com.example.demo.Ads" },
    "meta": { "com.google.android.gms.ads.APPLICATION_ID": "ca-app-pub-3940256099942544~3347511713" },
    "dependencies": ["com.google.android.gms:play-services-ads:24.0.0"]
  }
}
```

```java
// android/java/com/example/demo/Ads.java
package com.example.demo;

import com.google.android.gms.ads.AdRequest;
import com.google.android.gms.ads.LoadAdError;
import com.google.android.gms.ads.MobileAds;
import com.google.android.gms.ads.rewarded.RewardedAd;
import com.google.android.gms.ads.rewarded.RewardedAdLoadCallback;
import org.castrel.CastrelBridge;

public class Ads extends CastrelBridge {
    private RewardedAd video;

    @Override
    public void onCreate() {
        MobileAds.initialize(activity());
        load();
    }

    private void load() {
        RewardedAd.load(activity(), "ca-app-pub-3940256099942544/5224354917",
            new AdRequest.Builder().build(), new RewardedAdLoadCallback() {
                @Override
                public void onAdLoaded(RewardedAd ad) {
                    video = ad;
                    send("ready");
                }

                @Override
                public void onAdFailedToLoad(LoadAdError error) {
                    send("none");
                }
            });
    }

    @Override
    public void call(String name, String data) {
        if (!name.equals("show") || video == null) return;
        RewardedAd ad = video;
        video = null;
        ad.show(activity(), reward -> send("reward"));
        load();
    }
}
```

```rook
import game
import game.android as android

class Shop extends App {
    var coins: Int = 0
    var ready: Bool = false

    override fn update(dt: Float) {
        for message in android.messages("ads") {
            if message == "ready" { this.ready = true }
            if message == "reward" { this.coins += 50 }
        }
        if this.ready && pressed("pointer") {
            this.ready = false
            android.call("ads", "show", "")
        }
    }

    override fn draw() {
        clear(0x171633)
        text("COINS ${this.coins}", 20, 60, 0xffd34d, 2)
        if this.ready { text("TAP: WATCH A VIDEO FOR 50 COINS", 20, 100, 0xffffff, 1) }
    }
}

fn main() { run(Shop(), 320, 180, "Shop", 3) }
```

Give the reward only after the message, not when the video opens. The offer never appears where no ad is ready, so the game needs no other version for computers. Test the reward with a replay line such as `30 message=ads:ready message=ads:reward`.

Other libraries work the same way. For purchases, let `call("buy", "coins_100")` start the flow of the [Play Billing Library](https://developer.android.com/google/play/billing), and `send` the product when Google has confirmed it.

## Continue in Android Studio

Write the whole project to a new folder:

```sh
rook build demo --target android -- --project demo-studio
```
