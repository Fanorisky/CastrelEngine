# Engine guide

[Overview](../README.md) · [Neon Relay walkthrough](relay.md) · [Rook language guide](https://github.com/Fanorisky/RookLang/blob/main/docs/language.md)

Use the `rook` executable that ships with Castrel Engine. The SDK includes the [game module](../lib/game.rook), the [3D module](../lib/three.rook), and a CastleVM build with SDL2 and PNG support.

## Your first scene

Create a project and check the starter test.

```sh
rook new demo --game
rook test demo
rook run demo --watch
```

The [template](../templates/game.rook) draws a square that moves with the arrow keys. Press **Esc** to quit. Replace `demo/src/main.rook` with this example and restart it with `rook run demo`. The circle moves horizontally at a fixed simulation rate.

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

A change to the module list, signatures, class layouts, declaration order, active functions, or suspended coroutine code can require a restart. If compilation fails, the VM prints a diagnostic and keeps running the last working program. Hot reload applies to source execution. Cached PNG and WAV assets stay loaded for the session.

## Time and input

| API | Behavior |
| --- | --- |
| `delta()` | Returns 1/60 second per simulation step |
| `frame()` | Counts completed frames, starting at zero |
| `down("left")` | True while a key is held |
| `pressed("space")` | True on the first frame of a key press |
| `mouseX()`, `mouseY()` | Return the pointer position in logical screen coordinates |
| `down("mouse1")`, `pressed("mouse3")` | Read the left and right mouse buttons |

Key names follow SDL and ignore case. Examples include `"a"`, `"enter"`, `"escape"`, and `"up"`. Windowed execution targets 60 frames per second. A slow frame can put the simulation behind real time.

## Replays and screenshots

Use `--input FILE` to supply a recorded set of pressed keys. Each line starts with a zero-based frame number and lists **all** keys held at that point. The state persists until the next entry. A number on its own releases all keys. A hash starts a comment.

```text
0 right
25 right space
26 right
70
```

This replay holds Right for 70 frames and presses Space for one frame. The [Moonkeep replay](../examples/moonkeep/perfect.input) completes a full level.

```sh
rook run examples/moonkeep --headless --frames 550 \
  --input examples/moonkeep/perfect.input --screenshot moonkeep.png
```

Expect `Moonkeep cleared: 9/9, falls: 0`. The screenshot captures the logical canvas at exit. Headless execution disables display, audio output, and frame pacing. The CLI defaults to one headless frame. `--frames N` ends a loop that checks `running()` after N presentations. Use `--limit N` for an independent instruction budget.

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

<p align="center">
  <img src="media/moonkeep.png" width="48%" alt="Moonkeep title screen">
  <img src="media/gameplay.png" width="48%" alt="A Moonkeep jump across a gap above the city">
</p>

Save this example as `sprite.rook` and run `rook run sprite.rook --assets examples/moonkeep/assets` from the repository root.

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

`TileMap(cols, rows, size, cells, image, atlasCols)` takes a row-major integer array with one ID per cell. Zero means empty. Positive IDs select solid tiles starting at one. `at(col, row)` returns zero outside the map. `solid(x, y)` takes world coordinates. `collides(box)` checks overlapping tiles and `draw(view)` restricts work to the visible area. [Moonkeep's movement code](../examples/moonkeep/src/level.rook) resolves horizontal and vertical collisions separately.

## Assets and audio

Asset paths resolve relative to the project's `assets/` directory. For a standalone source file, put that directory beside the file. Bytecode and native executables look beside the program first, then one level up for programs in `out/`. Select another root with `--assets DIR`. PNG and WAV assets are cached by path until the runtime exits.

- `tone(frequencyHz, seconds)` plays a sine wave at 10–20,000 Hz for up to 10 seconds. The duration must be positive.
- `sound("chime.wav")` loads a WAV clip. Pass the handle to `play(handle, volume)` with a volume from 0 to 1.
- The mixer supports 16 simultaneous voices. A missing audio device leaves the game playable in silence.

The example assets are included. See [asset generation](../CONTRIBUTING.md#regenerate-example-assets) to reproduce them from C++.

## Renderer selection

Pass the same options to `rook run`, `castlevm`, or a bundled game.

| Option | Behavior |
| --- | --- |
| `--renderer auto` | Default. Try OpenGL in a window and fall back to software if context creation fails. Headless runs use software. |
| `--renderer gl` | Require OpenGL 3.3 Core. A missing context produces an error. |
| `--renderer software` | Draw into an SDL surface on the CPU. |
| `--render-stats` | Write the selected backend, frame count, and available driver and draw statistics to standard error. |

The OpenGL backend draws into an RGBA8 framebuffer at the logical resolution with a 24-bit depth buffer. It batches consecutive solid primitives, sprites sharing a texture, and camera-space triangles. A change of texture or projection flushes the current batch. Presentation scales the framebuffer with nearest-neighbor filtering. Only a requested screenshot reads the pixels back to the CPU.

To exercise the shaders without a window, run the following command on Linux with an EGL driver.

```sh
rook run examples/citadel.rook --renderer gl --headless --frames 8 \
  --render-stats --screenshot build/citadel-gl.png
```

Use `xvfb-run -a` with `SDL_VIDEODRIVER=x11` if the SDL installation lacks an offscreen driver. Mesa llvmpipe runs OpenGL shaders on the CPU and is useful for automated tests. Check the renderer string before collecting GPU measurements. Compare screenshots on the same backend and driver. Edge coverage, floating-point precision, and alpha rounding can vary across renderers.

## Indexed 3D scenes

The [three module](../lib/three.rook) includes `Mesh3DModel`, `Camera3D`, `Sky3D`, `Light3D`, `Material3D`, and `GpuScene3D`. Load an OBJ mesh after opening the game window. The renderer uploads indexed vertex data once and batches scene instances that use the same mesh and texture. Configure the perspective camera, sky colors, sunlight, fog, and optional directional shadow map before submitting draws. Up to four point lights can be added during a scene pass.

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

Run the checked-in example with `rook run examples/gpu-scene.rook --assets examples/gpu-scene/assets`. The OBJ is indexed and uploaded at load time. The software renderer applies perspective projection, depth testing, flat directional and point lighting, and fog. It does not draw the GPU directional shadow map.

## 3D meshes

The [three module](../lib/three.rook) provides `Vec3`, `Face3D`, `Mesh3D`, and `OrbitCamera`. In camera space, positive Z points forward and positive Y points up. Construct geometry once and update the camera each frame.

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

The underlying `triangle3D` primitive takes three camera-space positions, a focal length in pixels, and a color. The [software rasterizer](../src/runtime/raster.hpp) and [OpenGL pipeline](../src/graphics/gl.cpp) clip geometry at Z = 0.05. Triangles are double-sided with flat colors. Each `clear` resets depth. See [Citadel](../examples/citadel.rook) for a complete scene.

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

[Signals](../lib/game/events.rook) call listeners in registration order. `connect` and `once` return IDs local to that signal. A one-shot listener disconnects before its callback executes, including during nested emissions. `disconnect(id)` removes a listener immediately and returns true if it was active. `clear()` removes all listeners. Listeners added during delivery participate in the next emission.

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

This prints three ticks. Call `jobs.update()` once inside `update(dt)` to advance the [scheduler](../lib/game/tasks.rook). Skip that call to pause scheduled work. `after(n, callback)` fires once on tick n and `every(n, callback)` repeats every n ticks. Both require n ≥ 1.

Pass a custom `Coroutine<Void>` to `start(job)`. A task handle supports `active()` and `cancel()`. `clear()` cancels all jobs. Tasks added during an update begin on the next update. See how [Neon Relay](relay.md) combines tasks with typed events.
