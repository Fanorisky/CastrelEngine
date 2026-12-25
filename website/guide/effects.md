# Post effects and render targets

Post effects change the finished picture. Render targets draw a scene into an image that you can place anywhere. Both need [OpenGL](/guide/performance#renderers).

<LiveSample id="post-effects" />

## Post effects

Set the values you want and call `apply()` after drawing the world. Draw text and menus afterwards to keep them sharp.

```rook
import game
import three
import three.effects as effects
import three.material as material
import three.mesh as mesh
import three.scene as scene

class Neon extends App {
    var world: scene.World = scene.World()
    var post: effects.PostProcess = effects.PostProcess()

    override fn init() {
        let ring = this.world.addChild(mesh.torus(64, 16, 0.06))
        ring.scale = Vec3(3, 3, 3)
        ring.rotation.x = 1.2
        ring.setMaterial(material.pbr(0xff3d81, 0.5, 0).glow(0xff3d81, 2))
        this.world.sky.background = false
        this.post.bloom = 0.6
        this.post.threshold = 0.5
        this.post.vignette = 0.4
        this.post.fxaa = true
    }

    override fn draw() {
        clear(0x0b0c14)
        this.world.draw()
        this.post.apply()
        text("NEON", 12, 12, 0xffffff, 2)
    }
}

fn main() { run(Neon(), 640, 360, "Neon", 2) }
```

| Field | Effect | Range | Start value |
| --- | --- | --- | --- |
| `bloom` | Bright areas shine beyond their edges | 0 to 8 | 0 |
| `threshold` | Brightness at which bloom begins | 0 to 1 | 0.8 |
| `vignette` | Darker corners | 0 to 1 | 0 |
| `exposure` | Overall brightness | 0 to 16 | 1 |
| `contrast` | Difference between light and dark | 0 to 4 | 1 |
| `saturation` | Strength of colors. 0 is gray | 0 to 4 | 1 |
| `tint` | Multiply with a color | `0xRRGGBB` | White |
| `fxaa` | Smooth jagged edges | on, off | off |

`apply()` returns `false` and changes nothing when effects are not available. The game still works, so no check is needed. The effects also work on 2D games. Write your own with a [screen shader](/guide/shaders#a-shader-for-the-whole-screen).

## Render to a texture

<LiveSample id="render-target" />

A `RenderTarget` is a second canvas. Everything between `begin` and `end` goes into it, and `draw` shows the result.

```rook
import game
import three
import three.camera as camera
import three.effects as effects
import three.mesh as mesh
import three.scene as scene

class Minimap extends App {
    var world: scene.World = scene.World()
    var front: Camera3D = Camera3D()
    var above: camera.Orthographic = camera.Orthographic(8)
    var map: [effects.RenderTarget] = []

    override fn init() {
        for i in 0..4 {
            this.world.addChild(mesh.cube()).position = Vec3(i * 1.5 - 2, 0, i)
        }
        this.above.eye = Vec3(0, 20, 0)
        this.above.target = Vec3(0, 0, 0.01)
        if effects.supported() { this.map = [effects.RenderTarget(160, 90)] }
    }

    override fn draw() {
        for map in this.map {
            map.begin()
            clear(0)
            this.world.camera = this.above
            this.world.draw()
            map.end()
        }
        clear(0)
        this.world.camera = this.front
        this.world.draw()
        for map in this.map { map.draw(470, 10) }
    }

    override fn shutdown() { for map in this.map { map.dispose() } }
}

fn main() { run(Minimap(), 640, 360, "Minimap", 2) }
```

A render target stops the game with an error when OpenGL is missing, so check `effects.supported()` first. Targets cannot be nested, and up to 64 can exist at once. `drawScaled(x, y, width, height)` stretches the image.

`image()` returns a texture that always shows the picture of the last `end`. Give it to a [shader](/guide/shaders) with `setTexture`, or draw it with `blit`. Lighting for 2D games works this way: draw colors and surface directions into two targets, and let a screen shader combine them.

Other uses are mirrors, security monitors, split screens and slow-changing backgrounds that you draw once and reuse.

A device can discard its graphics, as Android does with games in the background. Castrel brings images and meshes back, but render targets come back empty. Targets that you draw in every frame need nothing. For one that you draw only once, check `restored()` from `game.graphics` in `draw()`. It is `true` for one frame after that happened.

```rook
import game
import game.graphics as gfx
import three.effects as effects

class Map extends App {
    var map: [effects.RenderTarget] = []

    fn paint() {
        for map in this.map {
            map.begin()
            clear(0x224422)
            map.end()
        }
    }
    override fn init() {
        if effects.supported() { this.map = [effects.RenderTarget(160, 90)] }
        this.paint()
    }
    override fn draw() {
        if gfx.restored() { this.paint() }
        clear(0)
        for map in this.map { map.draw(0, 0) }
    }
}

fn main() { run(Map(), 320, 180, "Map", 3) }
```
