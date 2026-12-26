# One game, every platform

The same project runs on Linux, Windows, Android and in browsers. You write the game once, and ask where it runs only when you want something to differ.

```sh
rook run demo
rook run demo --target android
rook run demo --target web
```

## What works where

| Feature | Linux | Windows | Android | Web |
| --- | --- | --- | --- | --- |
| 2D, text, 3D, shaders | Yes | Yes | Yes | Yes |
| [Compute shaders](/guide/shaders) with workgroups | Yes | Yes | With OpenGL ES 3.1 | No |
| Sound and music | Yes | Yes | Yes | After the first click or tap |
| Keyboard, mouse, gamepad | Yes | Yes | Yes | Yes |
| [Touch](/guide/touch) | Touch screens | Touch screens | Yes | Yes |
| [Tilt and shake](/guide/touch#tilt-and-shake) | No | No | Yes | Some phones |
| [Vibration](/guide/device#vibration) | No | No | Yes | Some phones |
| [Saved data](/guide/save-data) | Yes | Yes | Yes | In the browser |
| `http.get`, `http.send`, WebSocket | Yes | Yes | Yes | [With the other site's permission](/guide/web#what-is-different-in-a-browser) |
| TCP connections and servers | Yes | Yes | Yes | No |
| [Native plugins](/guide/plugins) | Yes | Yes | Yes | [With Emscripten](/guide/web) |
| [Change the running game](/guide/debugging) | Yes | Yes | Yes | No |
| [Java and Kotlin code](/guide/android#java-and-kotlin) | No | No | Yes | No |

On Android, network access needs `"permissions": ["INTERNET"]` in the [settings](/guide/android).

A feature that is missing never stops the game by itself. `system.vibrate`, `input.rumble` and `android.call` return `false`, and `shader.supports("compute")` tells you before you use it.

## Ask where the game runs

```rook
import game
import game.input as input
import game.system as system

fn main() {
    window(320, 180, "Where", 3)
    var language = "en"
    for wanted in system.languages() {
        if wanted == "id" || wanted == "id-ID" { language = "id" }
    }
    while running() {
        clear(0x171633)
        text(system.platform(), 10, 10, 0xffffff, 1)
        if language == "id" { text("Halo", 10, 30, 0xffffff, 1) }
        // Show the button that the player has at hand.
        let device = input.lastDevice()
        if device == "touch" { text("TAP TO JUMP", 10, 50, 0xffffff, 1) }
        else if device == "gamepad" { text("A TO JUMP", 10, 50, 0xffffff, 1) }
        else { text("SPACE TO JUMP", 10, 50, 0xffffff, 1) }
        present()
        if frame() == 60 { quit() }
    }
}
```

| Function | Result |
| --- | --- |
| `system.platform()` | `"linux"`, `"windows"`, `"android"` or `"web"` |
| `system.mobile()` | Whether players use fingers, as on phones and in their browsers |
| `system.languages()` | The languages that the player prefers, best first, such as `"pt-BR"` or `"id"` |
| `input.lastDevice()` | `"touch"`, `"gamepad"`, `"keyboard"` or `"mouse"`, whichever was used last |

Call these after `window`. Replays and headless runs always speak English, so their results do not depend on the computer.

## Test on the real thing

`rook test` runs your [tests](/guide/testing) on this computer. Add a target to run the same tests on a phone or in a browser.

```sh
rook test demo --target android
rook test demo --target web
```

The game starts anew for every test. Tests have a minute each, and a crash fails only the test that caused it. On the web, tests that stop answering end the run. Keep the browser tab in front, because hidden pages are slowed down. For a browser without a window, start the tests with `-- --no-open` and open the printed address yourself.

Castrel checks itself this way. The [same tests](https://github.com/Fanorisky/CastrelEngine/tree/main/tests/platforms) run on Linux, Windows, an Android emulator and Chromium for each release.
