# Engine guide

[Overview](../README.md) · [Rook language guide](https://github.com/Fanorisky/RookLang/blob/main/docs/language.md)

Use the `rook` executable that ships with Castrel Engine. The SDK includes the [game modules](../lib), the [`three` module](../lib/three.rk), and a CastleVM build with Castrel's shared platform runtime.

## Rook API modules

Castrel groups gameplay APIs by purpose. Most game code uses the Rook modules, while the native platform handles graphics, audio, files, and input.

| Module | API |
| --- | --- |
| `game` | Fixed-step loop, scene lifecycle, 2D scene graph, vectors, sprites, and legacy drawing |
| `game.animation` | Scalar tweens, easing, sequences, parallel tracks, and completion signals |
| `game.assets` | Typed asset tickets, asynchronous preloading, caching, reference counts, and reload |
| `game.audio` | 32-voice stereo mixer, streaming music, buses, panning, pitch, seeking, and fades |
| `game.camera` | Smooth follow, zoom, screen and world conversion, and camera shake |
| `game.debug` | Frame time, what limits it, reports, renderer capabilities, draw counts, and [overlays](#finding-what-is-slow) |
| `game.display` | Window size, fullscreen, vsync, screenshots, and the safe area of the display |
| `game.events` | Typed signals with one-shot subscriptions and owner or group management |
| `game.graphics` | Affine transforms, clipping, alpha, blend modes, sprites, polygons, thick lines, and window scaling |
| `game.input` | Keyboard, mouse, text, gamepads, action maps, analog axes, and deterministic replay |
| `game.math` | Interpolation, movement, angles, and reproducible random streams |
| `game.particles` | Bounded 2D emitters with lifetime, gravity, and color and size curves |
| `game.save` | Typed save slots, JSON access, user preferences, and the save folder |
| `game.sprites` | Atlas regions, nine-slice panels, scene sprites, and animation clips |
| `game.state` | Scene stack transitions, state machines, stopwatches, countdowns, and object pools |
| `game.quality` | Sharpness that adapts to the speed of the device |
| `game.system` | Platform, languages, clipboard text, web pages and phone vibration |
| `game.tasks` | Tick-based callbacks and coroutine scheduling with owner and group controls |
| `game.text` | FreeType font loading, measuring, wrapping, alignment, and UTF-8 editing |
| `game.tiles` | Editable tile layers, neighbor-based autotiling, and visible-region culling |
| `game.touch` | Simultaneous touches with stable identifiers, logical positions, and press and release edges |
| `game.android` | Java and Kotlin code of an Android game |
| `game.motion` | How the player tilts and shakes a phone |
| `game.touchpad` | On-screen buttons and analog sticks for touch screens |
| `game.ui` | Themed controls, layouts, lists, trees, tables, drag and drop, menus, dialogs, and text editing |
| `game.ui.windows`, `game.ui.forms`, `game.ui.play` | Windows, tab views and side bars, forms with checks and calendars, and meters, cooldowns, radial menus and key binding for games |
| `three` | 3D vector and quaternion math, OBJ and static glTF/GLB, scene graphs, PBR materials, and lights |
| `three.camera` | Perspective, orthographic, orbit, and free cameras |
| `three.debug` | Renderer features, per-frame counters, and 2D and 3D debug drawing |
| `three.effects` | OpenGL render targets, bloom, FXAA, vignette, color grading, and tint |
| `three.environment` | Sky gradients and panorama backgrounds, fog, and shadow controls |
| `three.light` | Sun, point lights, and cone-configured spotlights |
| `three.material` | Reusable PBR materials and texture map settings |
| `three.math` | Quaternions, 4x4 transforms, vectors, and planes |
| `three.mesh` | Static mesh loading and cube, plane, sphere, cylinder, cone, and torus primitives |
| `three.particles` | Camera-facing 3D billboards and bounded particle emitters |
| `three.scene` | Hierarchical 3D worlds, node lifecycle, lights, visibility, and level-of-detail selection |

Import a module through an alias, for example `import game.input as input`. Existing functions such as `rect`, `blit`, `text`, and `triangle3D` remain usable. Rendering, resources, audio, and input run through the same platform for source, CastleVM, and native builds.

### Lifecycle and simulation

`GameConfig` controls logical resolution, window title, fullscreen, vsync, resizability, presentation rate, and fixed simulation rate. `runWithConfig` calls `init`, `resize`, `pause`, `resume`, `shutdown`, and `dispose` at their corresponding lifecycle points. Its simulation defaults to 60 updates per second. With `pauseOnBlur`, all sound waits while the window has no focus. An open `ui.Dialog` or `ui.Dropdown` uses Esc before `quitOnEscape` does, and a game can do the same with `input.claim("escape")`. Replays and headless runs advance exactly one simulation tick per presented frame.

`run()` and `GameConfig` request VSync by default and limit presentation to 60 FPS. On a 120 Hz display, Castrel asks OpenGL to show each frame for two refreshes. If the driver refuses, Castrel tries one refresh and uses the timer to limit the frame rate. Check `display.vsync()` after the window opens. Set `config.vsync = false` to allow unsynchronized swaps, which can cause tearing. Set `config.targetFPS = 0` to remove the timer limit.

`config.gcBudgetMicros` gives the heap 250 microseconds per frame by default to sweep unused text and byte storage and identify dense blocks of scalar objects. Zero disables the slices. The clock is checked between blocks, so a slice can run slightly over. Root tracing and finalization still run synchronously. In a recorded report, `gcSweepMillis` measures slices separately from `gcMillis` for full collections.

For a game embedded in an editor, `host.preview(1, 0)` stops picture transfers. If the game only changes state in `update()`, set `config.skipHiddenDraws = true` to skip `draw()` and `drawUI()` while the preview is hidden. The game keeps updating. Leave this off for games that change state while drawing or rely on the previous frame's pixels.

`Node2D` stores local position, rotation, and scale and resolves its global transform through its parent chain. Add and remove nodes during update safely. `Node3D` provides the same parent transform model for 3D. Scene stacks handle push, pop, replace, and cross fades. The task scheduler, signal connections, pools, and animation timelines let gameplay own and cancel work explicitly.

### Input and rendering

`InputMap` supports keyboard, mouse, gamepad buttons, and analog axes. The replay format records held keys, touches and controller buttons alongside per frame wheel, pointer, text, resize, and controller axis data. Replay does not depend on attached hardware. Call `consume()` between multiple simulation ticks that share one presentation frame.

The 2D renderer accepts nested transforms, rectangular clipping, opacity and alpha, additive and multiply blends, rounded rectangles, thick lines, polygons, rotated or flipped sprites, and nine slice images. `TileLayer.draw(view)` limits work to the visible tile region and reports how many cells it drew. `Camera2D` offers smooth following, zoom, coordinate conversion, and shake.

`game.text` supports TTF and OTF fonts. `measure` reports dimensions, while `drawBox` takes a top-left position, optional wrap width, and left, center, or right alignment. UTF-8 input comes from `typedText()`, or from `typedParts()` with a cut at every Backspace, and `TextInput` handles caret movement, selection, deletion, and cursor display.

### Assets, audio, and saves

`AssetManager.preload(kind, path)` returns a ticket that can be checked with `ready()` or `error()`. PNG, JPEG, Aseprite, WAV, OGG, TTF/OTF, JSON, and supported model data decode on workers. GPU upload happens on the main thread. A failed reload keeps the previously published asset. Call `reloadChanged()` during development to reload files whose timestamp or size changed. It tries each failed version once. Release each ticket when its owner is finished. `count()` reports live tickets; `trackedCount()` also includes released ticket wrappers awaiting compaction. `clear()` releases all live tickets and drops the manager's wrappers.

`Texture2D` and sprite regions are borrowed views. Keep a live ticket or manager reference for as long as they are used, and treat their integer handles as runtime-local values that expire when the resource is released.

`Sound` exposes loaded effects and `Music` streams longer tracks. `Voice` controls volume, pan, pitch, and playback position. `AudioBus` has independent volume, pause, resume, and stop controls. Fades and crossfades advance on simulation ticks, so recorded tests can reproduce voice state. The built-in `tone` function remains available for short synthesized cues.

`SaveData` and `Preferences` store typed values as JSON under the platform user data directory. Writes replace the previous file atomically. [`save.directory`](#save-folder) returns the folder. JSON asset tickets also use atomic reload behavior.

### 3D models

`Mesh3DModel` loads OBJ, glTF 2.0, and GLB assets. glTF import retains static node hierarchy, indexed triangle geometry, UV coordinates, base color, metallic and roughness factors, and embedded or external base color images. The GPU renderer uses instancing and physically based lighting with up to 256 point, spot or area lights. Static meshes can also use normal, surface, emissive, and occlusion maps when loaded from glTF.

The software renderer draws 3D meshes with depth testing, perspective or orthographic projection, base color, UV base color textures, basic lighting, and fog. It does not apply GPU shadow maps or the additional PBR texture channels. Draco compression is outside this model loader.

## Input maps and UTF-8 text

An `InputMap` keeps gameplay controls separate from specific keys and controllers. Keyboard and mouse sources can be combined with named gamepad buttons. Analog stick bindings use a configurable dead zone. A button binding can be rebound at runtime, and `pressed()` and `released()` report simulation-tick edges.

```rook
import game
import game.input as input

fn main() {
    window(96, 64, "Input", 1)
    let actions = input.InputMap()
    actions.bind("confirm", "enter")
    actions.bind("confirm", "pointer")
    actions.bindGamepad("confirm", 0, "a")
    actions.bindAxis("move", "left", "right")
    actions.bindGamepadAxis("move", 0, "leftx", 1)
    actions.stickDeadzone = 0.2
    present()
}
```

A replay records held inputs by tick. Optional tokens describe pointer, touches, mouse wheel, Unicode text, resizing, controller axes and buttons, and focus. The [form replay](../tests/cases/forms.input) exercises keyboard, mouse, and text entry. Replay format and headless CLI options are described in [Replays and screenshots](#replays-and-screenshots).

Held arrow keys, Backspace, Delete, Tab and directions of a gamepad repeat. Every connected gamepad moves the focus with its direction pad or left stick, unless `root.focus.navigation` is `false`. `Button.held` is sent after half a second instead of `clicked`, `Label.wrap` breaks lines at a width, and `ScrollView.scrollbar` can hide the bar.

`TextInput` supports UTF-8-safe left and right caret movement, Home and End, Shift selection, Ctrl+A, C, X and V, deletion, submit signals, mouse placement, and drag selection. `select(start, end)` and `selection()` use Unicode scalar offsets. `secret` shows dots for a password and keeps it out of the clipboard. `maxBytes` limits the encoded input length while preserving UTF-8 character boundaries.

On desktop, text input is active from the moment the window opens, so a game can poll `typedText()` directly. Where text entry would open an on-screen keyboard, it starts on request. A `ui.Root` requests it while a `TextInput` has focus and stops it when focus leaves. Call `root.dispose()` when a scene stops updating its root. Without `game.ui`, call `startTextInput()` and `stopTextInput()`, and pass the edited area to `textInputArea(x, y, width, height, cursor)` to keep it visible above the keyboard. `textInputActive()` reports the current state. Replays deliver recorded text in either state.

On Android, Back leaves the game by default. After `trapBack(true)` it arrives as the `"back"` key, for example to open a pause menu. `trapBack(false)` restores the system behavior. An open `ui.Dialog` closes on Back in either case.

## Touch controls

`game.touch` reports up to ten fingers. `touches()` returns each `Touch` with an `id`, its position `x` and `y`, and the `startX` and `startY` where it began. Positions use logical canvas coordinates. The `id` stays the same until the finger lifts and can then be reused. A touch is listed with `held` false and `released` true for one tick after it lifts. A quick tap can report `pressed` and `released` together. `count()` returns the number of fingers held down. The first finger also moves the mouse pointer and presses `"pointer"`, so UI controls respond to touch.

`game.touchpad` builds on-screen controls. Each control follows the finger that started on it, so several work at once. Call `update()` once per simulation tick and `draw()` after resetting the camera. The mouse operates one control at a time for testing on a desktop. `available()` tells whether a touch screen is present or has been used.

```rook
import game
import game.input as input
import game.touchpad as touchpad

class Runner extends App {
    var controls: input.InputMap = input.InputMap()
    var stick: touchpad.VirtualStick = touchpad.VirtualStick(40, 140, 28)
    var jump: touchpad.VirtualButton = touchpad.VirtualButton(284, 140, 22, "JUMP")
    var x: Float = 160

    override fn init() {
        let stick = this.stick
        this.controls.bind("jump", "space")
        this.controls.bindSource("jump", this.jump)
        this.controls.bindAxis("move", "left", "right")
        this.controls.bindAxisSource("move", fn() -> Float { return stick.axisX() })
    }

    override fn update(dt: Float) {
        this.stick.update()
        this.jump.update()
        this.x += this.controls.axis("move") * 120 * dt
        if this.controls.pressed("jump") { tone(440, 0.05) }
    }

    override fn draw() {
        clear(0x171633)
        circle(this.x, 90, 10, 0xfee08c)
        if touchpad.available() { this.stick.draw(); this.jump.draw() }
    }
}

fn main() { run(Runner(), 320, 180, "Runner", 3) }
```

`VirtualStick.axisX()` and `axisY()` range from -1 to 1 with a radial `deadzone` of 0.15. Positive Y points down. Every control has `color`, `alpha`, and `enabled` fields. `InputMap.bindSource` accepts any `input.Source` subclass that overrides `down()`, `pressed()`, and `released()`, and `heldFor()` if it can be held.

## Compose 2D interfaces

A `ui.Root` lays out children and manages pointer hit tests, modal focus, keyboard navigation, and controller navigation. Containers reflow when their controls or available geometry change. Each control can override fill, text color, radius, or padding through its style.

```rook
import game
import game.ui as ui

fn main() {
    window(160, 96, "Menu", 1)
    let root = ui.Root()
    root.width = 160
    root.height = 96
    root.add(ui.Button("Continue", 12, 12, 136, 26))
    root.add(ui.CheckBox("Sound", 12, 48))
    root.update()
    clear(0x101522)
    root.draw()
    present()
}
```

## Render a 3D world

`three.scene.World` owns a camera, environment, local lights, and a node tree. A loaded static glTF scene keeps its imported node hierarchy and can share GPU geometry across instances. `three.environment.Environment` accepts an equirectangular panorama. Software rendering previews scene geometry, textures, lighting, and fog. `three.effects` render targets and post-processing currently require OpenGL.

## Your first scene

Create a project and check the starter test.

```sh
rook new demo --game
rook test demo
rook run demo --watch
```

The [template](../templates/game.rk) draws a square that moves with the arrow keys. Press **Esc** to quit. Replace `demo/src/main.rk` with this example and restart it with `rook run demo`. The circle moves horizontally at a fixed simulation rate.

```rook
import game

class Level extends Scene {
    var elapsed: Float = 0

    override fn update(dt: Float) {
        this.elapsed += dt
    }

    override fn draw() {
        clear(0x171633)
        circle(160 + sin(this.elapsed) * 80, 90, 12, 0xfee08c)
    }
}

class Demo extends App {
    override fn init() {
        this.setScene(Level())
    }
}

fn main() {
    run(Demo(), 320, 180, "Demo", 3)
}
```

`run(app, width, height, title, scale)` creates the window, calls `init()`, and enters the game loop. Each frame calls `update(delta())`, resets the 2D camera, calls `draw()`, and presents the canvas. The loop calls `shutdown()` on exit.

`App.setScene(next)` calls `leave()` on the active scene and `enter()` on its replacement. The default `App.update` and `App.draw` delegate to the active scene. A single-screen game can override those methods directly on `App`.

Load textures and sounds in `init()`, `enter()`, or objects constructed after the window opens. The argument `Demo()` is evaluated before `run`, so an app's field initializers run too early to load assets.

For a custom loop, call `window(w, h, title, scale)` once, check `running()` every iteration, and end each frame with `present()`. Calling `quit()` makes `running()` false. Each logical dimension must be 1–4096 pixels. The integer scale must be 1–16, with a maximum of 8192 physical pixels per dimension.

## Hot reload

With `rook run demo --watch`, the VM checks loaded source files at frame boundaries about every 150 ms. Try changing the circle's radius while the game runs. Compatible edits preserve the window, live objects, and score. A changed field initializer affects new objects.

A change to the module list, signatures, class layouts, declaration order, active functions, or suspended coroutine code can require a restart. If compilation fails, the VM prints a diagnostic and keeps running the last working program.

With `--watch`, the engine also checks loaded asset files about every 250 ms and replaces changed ones at a frame boundary. This covers `texture()` and `sound()` as well as `AssetManager` tickets, and handles stay valid. Meshes loaded with `Mesh3DModel.load()` are not tracked. A sound that is already playing finishes with the old clip, and image regions keep their coordinates, so drawing a region outside a smaller replacement image is an error. If a file cannot be loaded, the engine prints one `[castrel] keeping asset` line for that version and keeps the last good asset. Set `ROOK_WATCH=1` to enable the same checks for `castlevm` or a native build.

## Time and input

| API | Behavior |
| --- | --- |
| `delta()` | Returns the length of one simulation step in seconds, 1/60 by default or `1 / fixedHz` from `GameConfig` |
| `frame()` | Counts completed frames, starting at zero |
| `down("left")` | True while a key is held |
| `pressed("space")` | True on the first frame of a key press |
| `mouseX()`, `mouseY()` | Return the pointer position in logical screen coordinates, outside the canvas over [the bars](#window-scaling) |
| `down("mouse.left")`, `pressed("mouse.right")` | Read the left and right mouse buttons |
| `down("pointer")` | True while the left button or the first finger is down |
| `down("key.w")` | Read the key at the place of W on a US keyboard |

Key names follow SDL and ignore case. Examples include `"a"`, `"enter"`, `"escape"`, and `"up"`. `"shift"`, `"ctrl"` and `"alt"` stand for either side. `rook check` warns about names that do not exist. `input.heldFor(name)` and `InputMap.heldFor(action)` return the seconds since a press in simulation time.

A gamepad keeps its number until it is unplugged. The next one takes the lowest free number, `gamepadCount()` is one more than the highest number in use, and `input.gamepadConnected(index)` tells whether one is there. Windowed execution targets 60 frames per second. A slow frame can put the simulation behind real time.

## Window scaling

The canvas keeps the size passed to `window` or `GameConfig`. When the window or display has another size, `game.graphics.scaleMode(mode)` selects how the canvas fills it. Call it after the window opens, for example in `App.init`, or at any later time from a settings menu.

| Mode | Behavior |
| --- | --- |
| `"fit"` | Default. Scale as far as the aspect ratio allows and center the canvas between black bars |
| `"integer"` | Use the largest whole multiple that fits, for even pixels. Falls back to `"fit"` in a window smaller than the canvas |
| `"stretch"` | Fill the whole window and ignore the aspect ratio |
| `"expand"` | Fill the whole window by growing the canvas along one side |

```rook
import game
import game.graphics as graphics

fn main() {
    window(320, 180, "Scaling", 2)
    graphics.scaleMode("integer")
    clear(0x171633)
    present()
}
```

With `"expand"`, the size passed to `window` is the smallest canvas. A 384×216 game gets a 480×216 canvas on a 20:9 phone and 384×288 on a 4:3 tablet. Read `canvasWidth()` and `canvasHeight()` every frame and anchor the interface to the edges, because the size changes with the window. A canvas side never grows past 4096 pixels.

The pointer follows the same rectangle. Over the bars, `mouseX()` and `mouseY()` report positions outside the canvas, either negative or at least the canvas size. They are not clamped, so hit tests miss as they should. Check the range before using the pointer as an array index. Screenshots always contain the canvas without bars.

## Window and display

`game.display` switches the window at run time. Set `GameConfig.fullscreen` to start in fullscreen.

| API | Behavior |
| --- | --- |
| `setFullscreen(on)`, `toggleFullscreen()` | Enter or leave borderless fullscreen on the current display. Return `false` when the system refuses |
| `fullscreen()` | True while the window is fullscreen |
| `safeArea()` | Returns the `Box` of the canvas that is clear of notches, and of system bars outside fullscreen |
| `keyboardArea()` | Returns the `Box` of the canvas that an on-screen keyboard covers on Android. Its height is 0 while the keyboard is closed and on other systems |
| `keyboardPan(on)` | Whether Android moves the picture so that the keyboard does not cover the text field. On by default |
| `windowWidth()`, `windowHeight()` | The window size at the start of the frame, in window units |
| `setWindowSize(width, height)` | Resize the window to 1–8192 units per side. The canvas follows the [scale mode](#window-scaling). In fullscreen the size applies on leaving. Returns `false` when the system keeps another size |
| `setVsync(on)`, `vsync()` | Present on the display's refresh. `targetFPS` still limits the frame rate. `setVsync` returns `false` when the driver refuses |
| `screenshot(path)` | Save the canvas as a PNG with everything drawn so far. Returns `false` when the file cannot be written |

```rook
import game
import game.display as display

fn main() {
    window(320, 180, "Display", 2)
    while running() {
        if pressed("f11") { display.toggleFullscreen() }
        let safe = display.safeArea()
        clear(0x171633)
        text("SCORE 0", safe.x + 8, safe.y + 8, 0xffffff, 1)
        if pressed("f12") { display.screenshot("score.png") }
        present()
    }
}
```

Take a screenshot after drawing the frame. Called from `App.update`, it saves the previous frame. An existing file is replaced, and missing folders are not created. Browsers download the picture under the last part of the path. On a phone, save to the [save folder](#save-folder), which other apps cannot open.

Android games always start fullscreen, and their window size is fixed. In a browser the page decides the size. Browsers only allow fullscreen right after a key press or click, and always use vsync. Headless runs have no window, so the calls that change it return `false` and the safe area is the whole canvas. Screenshots still work.

## Clipboard and vibration

| `game.system` | Behavior |
| --- | --- |
| `clipboard()` | Returns the clipboard text, or an empty string when there is none |
| `setClipboard(text)` | Replace the clipboard text. Returns `false` when the system refuses |
| `vibrate(seconds, strength)` | Run the phone's motor for up to 10 seconds with a strength from 0 to 1. A zero stops it. Returns `false` without a motor |
| `platform()` | `"linux"`, `"windows"`, `"macos"`, `"android"` or `"web"` |
| `mobile()` | Whether players use fingers, as on phones and in their browsers |
| `languages()` | The preferred languages, best first, such as `"pt-BR"`. Headless runs return `"en"` |
| `openUrl(url)` | Show an `http` or `https` address in the browser. Returns `false` when that fails |

`input.lastDevice()` returns `"touch"`, `"gamepad"`, `"keyboard"` or `"mouse"`, whichever the player used last. `input.rumble(pad, low, high, seconds)` runs the two motors of a gamepad.

```rook
import game
import game.system as system

fn main() {
    window(320, 180, "Room code", 2)
    system.setClipboard("ROOM-42")
    while running() {
        if pressed("space") { system.vibrate(0.05, 0.6) }
        clear(0x171633)
        text(system.clipboard(), 8, 8, 0xffffff, 1)
        present()
        if frame() == 60 { quit() }
    }
}
```

On Android, `vibrate` needs `"permissions": ["VIBRATE"]` under `platforms.android` in `rook.json`. Browsers ignore the strength, and only some mobile browsers can vibrate. Desktops return `false`.

Read the clipboard only when the player asks to paste. Browsers may ask for permission, and the game waits for the answer. If the player declines, `clipboard()` returns the last text the game copied. Replays and headless runs use a private clipboard, so their results do not depend on the computer.

## Save folder

`save.directory(gameName)` returns the folder that holds the game's `SaveData` files and creates it if needed. The path ends with a separator, so a file name can follow directly. The name takes letters, digits, underscores and hyphens.

| Platform | Folder |
| --- | --- |
| Linux | `$XDG_DATA_HOME/Castrel/NAME/`, normally `~/.local/share/Castrel/NAME/` |
| Windows | `%APPDATA%\Castrel\NAME\` |
| Android | The app's private storage. Every name returns the same folder |
| Browser | A folder in the browser's storage, separate for each page address |

```rook
import game
import game.display as display
import game.save as save

fn main() {
    window(320, 180, "Photo", 2)
    clear(0x171633)
    display.screenshot(save.directory("photo") + "photo.png")
    present()
}
```

## Replays and screenshots

Use `--input FILE` to supply a recorded set of pressed keys. Each line starts with a zero-based frame number and lists **all** keys held at that point. The state persists until the next entry. A number on its own releases all keys. A hash starts a comment.

```text
0 right
25 right space
26 right
70
```

This replay holds Right for 70 frames and presses Space for one frame. The [Lentera replay](../examples/lentera/clear.input) plays through a cave.

```sh
rook run examples/lentera --headless --renderer gl --frames 300 \
  --input examples/lentera/clear.input --screenshot lentera.png
```

The screenshot captures the logical canvas at exit. Headless execution disables display, audio output, and frame pacing. The CLI defaults to one headless frame. `--frames N` ends a loop that checks `running()` after N presentations. Use `--limit N` for an independent instruction budget.

Touches use `touch0=x,y` to `touch9=x,y` in logical canvas coordinates. List every held touch on each line. A touch missing from the next line is released. Replayed touches do not move the mouse, so add `mouse=x,y mouse1` when a game reads both.

```text
0 touch0=40,140
10 touch0=60,140 touch1=284,140
20 touch0=60,140
30
```

## 2D drawing

The origin is the top-left corner. X increases to the right and Y increases downwards. Primitives take integer `0xRRGGBB` colors. The renderer rounds fractional drawing positions to pixels.

| Function | Effect |
| --- | --- |
| `clear(rgb)` | Fill the canvas and clear the depth buffer |
| `camera(x, y)` | Offset 2D drawing by (−x, −y) |
| `pixel(x, y, rgb)` | Plot a pixel |
| `line(x1, y1, x2, y2, rgb)` | Draw a thin line |
| `rect(x, y, w, h, rgb)` | Fill a rectangle |
| `circle(x, y, r, rgb)` | Fill a circle |
| `text(label, x, y, rgb, scale)` | Render a 5×7 bitmap font with capital letters, digits, and basic punctuation |
| `texture(path)` | Load a PNG and return an integer handle |
| `blit(id, sx, sy, w, h, x, y, scale, flip)` | Copy a source rectangle with scaling and optional horizontal flipping |

`Vec2` supports arithmetic, `add`, `scale`, `unit`, and `length`. Pass the target position, viewport size, and world size to `Camera.follow(target, view, world)` as vectors. Call `apply()` before drawing world objects and `reset()` before drawing the HUD.

## Sprites and collisions

Save this example as `sprite.rk` and run `rook run sprite.rk --assets examples/shared` from the repository root.

```rook
import game

fn main() {
    window(128, 128, "Sprite", 3)
    let hero = Sprite(texture("sprites.png"), 24, 24, 52, 52)
    hero.animate(0, 4, 10)
    while running() {
        if pressed("escape") { break }
        clear(0x171633)
        hero.flipped = down("left")
        hero.update(delta())
        hero.draw()
        present()
    }
}
```

Animation frames occupy horizontal strips in a zero-indexed atlas. Call `animate(row, count, fps)` when changing animations. Calling it every frame resets the animation clock. `bounds()` returns a scaled `Box(x, y, w, h)`. `contains(x, y)` excludes the right and bottom edges, and `overlaps(other)` returns false for boxes that only touch.

`TileMap(cols, rows, size, cells, image, atlasCols)` takes a row-major integer array with one ID per cell. Zero means empty. Positive IDs select solid tiles starting at one. `at(col, row)` returns zero outside the map. `solid(x, y)` takes world coordinates. `collides(box)` checks overlapping tiles and `draw(view)` restricts work to the visible area.

## Assets and audio

Asset paths resolve relative to the project's `assets/` directory. For a standalone source file, put that directory beside the file. Bytecode and native executables look beside the program first, then one level up for programs in `out/`. Select another root with `--assets DIR`. PNG and WAV assets are cached by path until the runtime exits. [Watch mode](#hot-reload) reloads them when their files change.

- `tone(frequencyHz, seconds)` plays a sine wave at 10–20,000 Hz for up to 10 seconds. The duration must be positive.
- `sound("chime.wav")` loads a WAV clip. Pass the handle to `play(handle, volume)` with a volume from 0 to 1.
- The mixer supports 32 simultaneous voices. When all are busy, a new sound replaces the oldest one-shot effect before loops or streams, and the music bus last. A missing audio device leaves the game playable in silence.

The example assets are included. See [asset generation](../CONTRIBUTING.md#regenerate-shared-assets).

## Renderer selection

Pass the same options to `rook run`, `castlevm`, or a bundled game.

| Option | Behavior |
| --- | --- |
| `--renderer auto` | Default. Try OpenGL in a window and fall back to software if context creation fails. Headless runs use software. |
| `--renderer gl` | Require OpenGL 3.3 Core. A missing context produces an error. |
| `--renderer software` | Draw into an SDL surface on the CPU. |
| `--render-stats` | Write the selected backend, frame count, and available driver and draw statistics to standard error. |

The OpenGL backend draws into an RGBA8 framebuffer at the logical resolution with a 24-bit depth buffer. It batches consecutive solid primitives, sprites sharing a texture, and camera-space triangles. A change of texture or projection flushes the current batch. Presentation scales the framebuffer with nearest-neighbor filtering and the selected [scale mode](#window-scaling). Only a requested screenshot reads the pixels back to the CPU.

To exercise the shaders without a window, run the following command on Linux with an EGL driver.

```sh
rook run tests/cases/particles3d.rk --renderer gl --headless --frames 8 \
  --render-stats --screenshot build/shapes-gl.png
```

Use `xvfb-run -a` with `SDL_VIDEODRIVER=x11` if the SDL installation lacks an offscreen driver. Mesa llvmpipe runs OpenGL shaders on the CPU and is useful for automated tests. Check the renderer string before collecting GPU measurements. Compare screenshots on the same backend and driver. Edge coverage, floating-point precision, and alpha rounding can vary across renderers.

## Indexed 3D scenes

The [three module](../lib/three.rk) includes `Mesh3DModel`, `Camera3D`, `Sky3D`, `Light3D`, `Material3D`, and `GpuScene3D`. Load an OBJ mesh after opening the game window. The renderer uploads indexed vertex data once and batches scene instances that use the same mesh and texture. Configure the perspective camera, sky colors, sunlight, fog, and optional directional shadow map before submitting draws. Up to 256 local lights can be submitted in one scene pass.

```rook
import game
import three

class Gallery extends App {
    var world: GpuScene3D = GpuScene3D()
    var model: Mesh3DModel = Mesh3DModel()
    var material: Material3D = Material3D()

    override fn init() {
        this.model.load("cube.obj")
        this.world.camera.eye = Vec3(0, 3, -9)
        this.world.camera.target = Vec3(0, 0, 2)
        this.world.sky.shadowSize = 0
        this.material.color = 0x7dbca4
    }

    override fn draw() {
        this.world.begin()
        for i in 0..12 {
            let x = (i % 4 - 1.5) * 2.2
            let y = (i / 4 - 1) * 2.1
            this.world.draw(this.model, Vec3(x, y, 2), Vec3(0, frame() * 0.01, 0),
                            Vec3(0.8, 0.8, 0.8), this.material)
        }
        this.world.end()
    }

    override fn shutdown() { this.model.release() }
}

fn main() { run(Gallery(), 384, 216, "Gallery", 1) }
```

Run the checked-in example with `rook run examples/gpu-scene.rk --assets examples/gpu-scene/assets`. The OBJ is indexed and uploaded at load time. The software renderer applies perspective projection, depth testing, flat directional and point lighting, and fog. It does not draw the GPU directional shadow map.

## 3D meshes

The [three module](../lib/three.rk) provides `Vec3`, `Face3D`, `Mesh3D`, and `OrbitCamera`. In camera space, positive Z points forward and positive Y points up. Construct geometry once and update the camera each frame.

```rook
import game
import three

class Scene3D extends App {
    var mesh: Mesh3D = Mesh3D()
    var view: OrbitCamera = OrbitCamera()

    override fn init() {
        this.mesh.block(0, 0, 0, 3, 2, 3, 0x8054e8)
    }

    override fn update(dt: Float) {
        this.view.yaw += dt
    }

    override fn draw() {
        clear(0x161328)
        this.view.draw(this.mesh)
    }
}

fn main() { run(Scene3D(), 320, 180, "Orbit", 3) }
```

`block(x, y, z, w, h, depth, rgb)` adds a box centered at the given position. For custom geometry, populate `mesh.vertices` and add `Face3D(a, b, c, rgb)` to `mesh.faces` using zero-based vertex indices. `quad` builds two triangles.

The underlying `triangle3D` primitive takes three camera-space positions, a focal length in pixels, and a color. The [software rasterizer](../src/runtime/raster.hpp) and [OpenGL pipeline](../src/graphics/gl.cpp) clip geometry at Z = 0.05. Triangles are double-sided with flat colors. Each `clear` resets depth.

## Typed events

```rook
import game.events as events

fn main() {
    let score = events.Signal<Int>()
    var total = 0
    let id = score.connect(fn(points: Int) { total += points })
    score.once(fn(points: Int) { print("First pickup ${points}") })
    score.emit(3)
    score.emit(5)
    score.disconnect(id)
    assert(total == 8, "score")
}
```

[Signals](../lib/game/events.rk) call listeners in registration order. `connect` and `once` return IDs local to that signal. A one-shot listener disconnects before its callback executes, including during nested emissions. `disconnect(id)` removes a listener immediately and returns true if it was active. `clear()` removes all listeners. Listeners added during delivery participate in the next emission.

## Timers and coroutines

```rook
import game.tasks as tasks

fn main() {
    let jobs = tasks.Scheduler()
    let beat = jobs.every(30, fn() { print("tick") })
    jobs.after(100, beat.cancel)
    for i in 0..120 { jobs.update() }
}
```

This prints three ticks. Call `jobs.update()` once inside `update(dt)` to advance the [scheduler](../lib/game/tasks.rk). Skip that call to pause scheduled work. `after(n, callback)` fires once on tick n and `every(n, callback)` repeats every n ticks. Both require n ≥ 1.

Pass a custom `Coroutine<Void>` to `start(job)`. A task handle supports `active()` and `cancel()`. `clear()` cancels all jobs. Tasks added during an update begin on the next update.

## Finding what is slow

Press F3 under `rook run`, or tap with four fingers on a phone. The monitor needs no change in the game. Finished games do not have it, but APKs for testing do.

| Line | Meaning |
|---|---|
| `FPS`, `AVG`, `1%` | Frames per second, the average time of a frame and the time of the slowest hundredth, in milliseconds |
| `GAME`, `ENGINE` | Processor time of your code and of the engine |
| `GPU`, `WAIT` | Time of the graphics card, and time until the display takes the next picture |
| `P95`, `P99` | The frame times that cover at least 95% and 99% of the last 120 frames |
| `GC`, `MAX` | Collections in the same window and the most time spent collecting in a single frame |
| `LIMIT` | What keeps the frame rate down: `GPU`, `CPU, GAME CODE`, `CPU, ENGINE`, or nothing when frames are on time |

Some drivers do not measure the graphics card. The monitor then says `NOT AVAILABLE`, and `PROBABLY GPU` when the processor mostly stood still inside the driver.

`RECORD 10 S` writes `castrel-report-….json` into the current folder and copies a short summary. A phone keeps the file in Downloads and opens the menu for sharing. The report names the device, the driver and the times of every frame, and the slowest frames with what happened in them. It holds no names of people or folders, and nothing is sent by itself. Names that you give to `measure`, `count` and `mark` are part of it. To record a whole run from its first frame:

```sh
CASTREL_DEBUG_REPORT=report.json rook run .
```

The report works with the normal JIT. In Rook, `--profile` switches to the interpreter and changes the timings.

In `summary`, `overBudget` counts frames longer than their target, including small timing fluctuations.
`gcOverBudget` counts how many of those frames included a collection. The graph marks frames in red
when they run over 1.5 times the target. Without a target the graph compares each frame with the average.

Use `columns` to read each row of `frames`. The GC columns include allocations, heap objects at the
end of the frame, objects reclaimed and time spent marking and cleaning up. `gcMillis` includes
all collections on the game thread during that frame. This time already counts towards the frame.
`swapMillis` is the part of `wait` spent presenting the picture. An editor preview that copies
pixels from the GPU adds to `readbacks`, `previewReadbacks` and `previewBytes`. Sharing a texture
directly avoids that copy.

A game can add its own parts to the monitor and to reports:

```rook
import game
import game.debug as debug

class Arena extends App {
    var enemies: [Vec2] = [Vec2(20, 20), Vec2(60, 40)]
    var rich: Bool = true
    fn think() { for enemy in this.enemies { enemy.x += 1 } }
    override fn update(dt: Float) {
        debug.measure("ai", fn() { this.think() })
        debug.count("enemies", this.enemies.length)
        if frame() == 60 { debug.mark("boss appears") }
        if debug.frameTimes().limit == "gpu" { this.rich = false }
    }
    override fn draw() {
        clear(0x203040)
        for enemy in this.enemies { rect(enemy.x, enemy.y, 8, 8, 0xff5d73) }
    }
}
fn main() { run(Arena(), 320, 180, "Arena", 2) }
```

`debug.view("overdraw")` gets brighter where pixels are drawn many times, `debug.view("batches")` gives each draw call a color, and `debug.view("wireframe")` shows the edges of triangles. `debug.view("")` shows the game again.
