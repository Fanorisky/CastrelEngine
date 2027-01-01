# Performance

A game has 16.67 milliseconds per frame at 60 frames per second. Measure first, then change one thing at a time.

## Measure

```sh
rook run demo --render-stats
rook run demo --headless --frames 600 --input play.input --profile
```

The first command prints the renderer and draw counts when the game closes. The second finds [slow functions](/guide/debugging#find-slow-code). Use the same [replay](/guide/testing#replays) before and after a change, otherwise you compare two different games.

Press **F3** to see frame times with the JIT running. If the average looks good but the game stutters, [open a frame report](/guide/frame-times) and compare the slowest frame with the one that spent the most time collecting garbage.

Reusing objects in a busy loop can reduce the number of collections. For a large world, use compact arrays for numeric data where practical. The engine can mark dense blocks of scalar records together. Objects that refer to other objects still require individual tracing.

Test on the slowest device you want to support. A phone or browser can be many times slower than your computer.

On the web, `gfx.sharp()` can make a small game draw at the full resolution of a dense screen.
Doubling both dimensions quadruples the number of pixels. Try `gfx.sharp(2)` to limit the
resolution while keeping smooth edges, as in [Collisions](/samples/collisions).
For menus and text, [draw the UI at screen resolution](/guide/ui#sharp-text-over-a-low-resolution-world) and reduce just the world resolution with `quality.Adaptive.updateWorld()`.
To display a render target, use `target.image()` with `blit()`. Reading `target.pixels()`
each frame makes the game wait for the GPU. [Render Passes](/samples/passes) shows how to
recolor the picture in a shader.

## Fewer draws

The renderer combines draws that follow each other and use the same image. Each switch to another image, blend mode or clip starts a new group.

- Put small images into one sheet and draw them as [regions](/guide/sprites#named-regions).
- Draw everything from one image before moving on to the next.
- Use [tile layers](/guide/tiles). They skip what is off screen, and the GPU draws a whole layer at once.
- Use [emitters](/guide/particles) instead of your own particle objects. The engine moves and draws them outside your Rook code.
- Keep thousands of moving things in a [sprite batch](/guide/sprites#thousands-of-sprites) instead of one node each.
- Skip your own objects outside the [camera's view](/guide/camera).

```rook
import game
import game.camera as camera

fn main() {
    let view = camera.Camera2D(320, 180)
    view.center = Vec2(500, 90)
    let visible = view.view()
    var drawn = 0
    for i in 0..100 {
        if visible.overlaps(Box(i * 40, 80, 16, 16)) { drawn += 1 }
    }
    assert(drawn < 12, "most coins are skipped")
}
```

## Animated models

The graphics card moves the vertices of each [rig](/guide/models#animated-models), and the processor only its bones. Fifty characters like `hero.glb`, with 11 bones, take 0.13 milliseconds of a 2.3 GHz server processor in each frame.

The processor moves the vertices as well when a game asks for `bounds()`, `partBounds()` or a [ray](/guide/3d-picking) against a rig, for skins with more than 1023 bones, and with the software renderer. For fifty of these characters that adds 1.7 milliseconds. Test against a sphere or a capsule around a character instead of its mesh.

## Sharpness that adapts

Heavy shaders cost as much as the pixels they fill. Draw them into a smaller [render target](/guide/effects#render-to-a-texture) and let `quality.Adaptive` choose its size. It checks both the number of late frames and the time taken by the last 40 frames. A 60 FPS game can alternate short and long frames on a 90 Hz display and still keep its resolution. The controller tries a sharper picture again after a while.

```rook
import game
import game.quality as quality
import three.effects as effects

class Heavy extends App {
    var sharp: quality.Adaptive = quality.Adaptive(0.3, 1)
    var target: [effects.RenderTarget] = []

    override fn draw() {
        this.sharp.update()
        if !effects.supported() { return }
        let width = int(canvasWidth() * this.sharp.value())
        let height = int(canvasHeight() * this.sharp.value())
        if this.target.length == 0 || this.target[0].width != width {
            for old in this.target { old.dispose() }
            this.target = [effects.RenderTarget(width, height)]
        }
        let picture = this.target[0]
        picture.begin()
        clear(0x304060)
        picture.end()
        picture.drawScaled(0, 0, canvasWidth(), canvasHeight())
    }
}

fn main() { run(Heavy(), 640, 360, "Sharpness", 2) }
```

For the whole world, call `sharp.updateWorld()` once per `draw()` in place of `sharp.update()`. Use a range from 0.125 to 1. The next frame uses that fraction of the usual world resolution in each dimension. To choose a fixed fraction yourself, use `quality.worldScale(0.75)`. A [separate UI](/guide/ui#sharp-text-over-a-low-resolution-world) keeps its own resolution. With the default `ui.INHERIT`, the UI follows the world.

The two numbers are the lowest and highest sharpness. Set `sharp.fps` when your game does not aim for 60 frames each second. `rate()` and `lateness()` return what it measured.

## A game inside an editor

An editor can use `game.embed.Host` to show a game running in another process. Call `host.resize(1280, 720, 2)` for a pane with 1280 × 720 screen pixels at twice the usual density. Call `host.preview()` when the player has the keyboard. While editing code, you can send fewer pixels without resizing the game or changing its simulation rate.

| Call | Picture sent to the editor |
| --- | --- |
| `host.preview(0.5, 30)` | 640 × 360, at most 30 times per second |
| `host.preview(1, 0)` | No new pictures. The game keeps running. |
| `host.preview()` | 1280 × 720 at the game's own rate |

The scale can range from 0.25 to 1. The rate can be 1 to 1000, 0 to hide the preview, or −1 to follow the game. Use `host.pause(true)` to stop the simulation.

Call `host.update()` before reading the latest picture. `width()` and `height()` count the pixels in that picture. `displayWidth()` and `displayHeight()` give its size on screen. Use the screen size to position the picture and pass pointer coordinates in screen pixels relative to its top left. `host.draw(x, y)` takes canvas coordinates and scales the picture for you.

On Linux, two OpenGL programs using EGL can share a texture through DMA-BUF. `host.sharedTexture()` tells how the last picture arrived. If either side lacks support, Castrel sends RGBA pixels through shared memory. Set `CASTREL_SHARED_TEXTURES=0` before starting the editor to compare the two paths. To measure the preview rate, divide the change in `host.shown()` by elapsed seconds.

## Less texture memory

Large pictures slow a phone down even when they look simple. [Compressed textures](/guide/textures) take a quarter of the memory or less, and `assets.limitTextures(1024)` halves the pictures of weak devices.

## Less work in update

- Create objects once and reuse them. Many new objects per frame give the memory cleaner more to do.
- Check only what is near. Compare grid cells before comparing every pair.
- Do slow checks, such as path finding, every few steps with a [timer](/guide/timers).

## 3D

- Share meshes and image maps between copies with [`mesh.instance`](/guide/models#many-copies).
- Move thousands of copies with a [mesh batch](/guide/3d-low-level#thousands-of-copies).
- Use `addLOD` and `maxDistance` for things far away.
- Lower the shadow size, or shrink the shadow radius, in [`sky.shadows`](/guide/sky#shadows).
- Bloom and FXAA cost time for every pixel. A smaller canvas helps on weak devices.

## Renderers

| `--renderer` | Behavior |
| --- | --- |
| `auto` | OpenGL in a window or on Android, or software when OpenGL is missing. Headless runs use software |
| `gl` | OpenGL 3.3 or newer. Stops with an error when it is missing |
| `software` | Draws on the CPU. The result is the same on every computer |

2D looks the same on both. The software renderer has no shadows, extra material maps, [post effects or render targets](/guide/effects), and simpler light.

`debug.driver()` returns the renderer's name while the game runs.

## Native builds

`rook run` compiles each function when it is first called, which takes a moment, and the web does the same for the whole game. [`rook bundle`](/guide/desktop) compiles with a C compiler, which takes longer and makes heavy game logic faster still. `--debug`, `--profile` and `--limit` interpret the code and are much slower. If the time goes into drawing, the difference is small. Measure the build you plan to ship.

Measurements of the example games are in the [performance reports](/reference/performance).
