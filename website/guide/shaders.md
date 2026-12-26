# Shaders

A shader is a small program for the GPU that decides where a shape is and which color each pixel gets. Write shaders in RKSL, the Rook Shading Language. Castrel compiles them for desktops, Android and browsers, so one file works everywhere.

Shaders need [OpenGL](/guide/performance#renderers). The software renderer checks them but draws with the default look, so games still run. `shader.supported()` tells you which one is active.

The [playground](/playground) runs shaders in your browser and shows every edit at once.

## A shader for sprites

Save this file as `assets/flash.rksl`. It blends a sprite with a color, for example when an enemy is hit.

```rksl
// flash.rksl
shader Flash {
    uniform color: Vec4 = Vec4(1)
    uniform amount: Float = 0

    fragment fn main(input: SpriteInput) -> Vec4 {
        return Vec4(mix(input.pixel.rgb, color.rgb, amount), input.pixel.a)
    }
}
```

`input.pixel` is the color that the sprite would have without the shader. A `uniform` is a value that the game sets. `use()` turns the shader on for the 2D shapes and sprites that follow, and `gfx.pop()` turns it off again.

```rook
import game
import game.graphics as gfx
import game.shader as shader

class Hit extends App {
    var hero: Int = 0
    var flash: [shader.Shader] = []
    var time: Float = 0

    override fn init() {
        this.hero = texture("sprites.png")
        this.flash = [shader.load("flash.rksl")]
        this.flash[0].setColor("color", 0xff4040)
    }

    override fn update(dt: Float) { this.time += dt }

    override fn draw() {
        clear(0x171633)
        this.flash[0].setFloat("amount", 0.5 + sin(this.time * 6) / 2)
        gfx.push()
        this.flash[0].use()
        blit(this.hero, 0, 0, 24, 24, 136, 66, 2, false)
        gfx.pop()
    }
}

fn main() { run(Hit(), 320, 180, "Flash", 3) }
```

To read other places of the sprite, declare `uniform texture: Sampler2D` and call `sample(texture, uv)`. The name `texture` is special. The engine fills it with the image that is being drawn.

| Method of `Shader` | Effect |
| --- | --- |
| `setFloat`, `setInt`, `setBool` | Set one number or flag |
| `setVec2`, `setVec3`, `setVec4` | Set a vector |
| `setColor(name, rgb, alpha)` | Set a `Vec3` or `Vec4` from `0xRRGGBB` |
| `setMatrix(name, values)` | Set a `Mat2`, `Mat3` or `Mat4`, one column after another |
| `setTexture(name, image, smooth)` | Set another image. Coordinates outside 0 to 1 repeat it |
| `setArray(name, values)` | Set all elements of an array, one after another |
| `setCube(name, images)` | Set a `SamplerCube` from six square images for +X, -X, +Y, -Y, +Z and -Z |
| `setInstanceFloat` and others | Set a value [for the next shape only](/guide/shaders-advanced#values-for-each-object) |
| `use()` | Draw 2D shapes with this shader. `shader.reset()` returns to the default |
| `apply()` | Redraw the whole canvas. See [below](#a-shader-for-the-whole-screen) |
| `prepare()` | Compile the current [variant](/guide/shaders-advanced#variants) now, such as while loading |
| `copy()` | Another set of values for the same shader |
| `dispose()` | Free the values |

A wrong name or type stops the game with a message such as `flash.rksl: no uniform 'colour'`.

## A shader for 3D objects

A surface shader receives the material and changes it before lighting. Return `Surface` to keep lights, shadows and fog, or `Vec4` for a final color without them.

```rksl
// flag.rksl
shader Flag {
    uniform time: Float
    varying fold: Float

    vertex fn main(input: SurfaceVertex) -> Vec3 {
        let wave = sin(input.local.x * 6 + time * 4)
        fold = wave
        return input.position + input.normal * wave * 0.08
    }

    fragment fn main(input: SurfaceInput) -> Surface {
        var surface = input.surface
        surface.color *= 0.85 + fold * 0.15
        surface.roughness = 0.9
        return surface
    }
}
```

A `varying` carries a value from the vertex stage to the fragment stage. Moved corners and `discard` change the shadow too. Attach the shader to a material.

```rook
import game
import game.shader as shader
import three
import three.material as material
import three.mesh as mesh
import three.scene as scene

class Banner extends App {
    var world: scene.World = scene.World()
    var flag: [shader.Shader] = []
    var time: Float = 0

    override fn init() {
        this.flag = [shader.load("flag.rksl")]
        let ball = this.world.addChild(mesh.sphere(48, 32))
        ball.setMaterial(material.pbr(0xd04848, 0.5, 0).shade(this.flag[0]))
        this.world.camera.eye = Vec3(0, 1, -4)
    }

    override fn update(dt: Float) { this.time += dt }

    override fn draw() {
        clear(0)
        this.flag[0].setFloat("time", this.time)
        this.world.draw()
    }
}

fn main() { run(Banner(), 640, 360, "Flag", 2) }
```

## A shader for the whole screen

A screen shader reads the finished picture. Call `apply()` after drawing the world and before the menus.

```rksl
// ripple.rksl
shader Ripple {
    uniform texture: Sampler2D
    uniform time: Float

    fragment fn main(input: ScreenInput) -> Vec4 {
        let shift = sin(input.uv.y * 40 + time * 5) * 0.004
        return sample(texture, input.uv + Vec2(shift, 0))
    }
}
```

```rook
import game
import game.shader as shader

class Underwater extends App {
    var ripple: [shader.Shader] = []
    var time: Float = 0

    override fn init() { this.ripple = [shader.load("ripple.rksl")] }
    override fn update(dt: Float) { this.time += dt }

    override fn draw() {
        clear(0x0e4a6b)
        for i in 0..8 { rect(20 + i * 36, 60, 18, 60, 0xffc766) }
        this.ripple[0].setFloat("time", this.time)
        this.ripple[0].apply()
        text("Depth 40 m", 8, 8, 0xffffff, 1)
    }
}

fn main() { run(Underwater(), 320, 180, "Ripple", 3) }
```

`apply()` returns `false` when the software renderer is active.

## Edit while the game runs

With `rook run --watch`, a saved `.rksl` file replaces the shader in the running game. Changes in imported files count too. A file with an error keeps the last working version, and the terminal names the line.

```text
[castrel] keeping asset flash.rksl: flash.rksl:7:16: 'main' needs Vec4, not Vec3
```

The SDK includes the compiler as `rkslc`. `rkslc flash.rksl` checks a file, and `rkslc flash.rksl --reflect` lists its uniforms. `rook build` compiles all shaders for web and Android games and stops at the first error.

## Continue

| Page | Contents |
| --- | --- |
| [Shaders in depth](/guide/shaders-advanced) | Join shaders, values for each object, variants, modules, tests |
| [Kernels](/guide/shaders-kernels) | Move a hundred thousand things on the graphics card |
| [RKSL reference](/guide/rksl) | Types, functions and inputs of the language |
| [Light and shadow in 2D](/guide/lighting-2d) | A complete use of shaders and render targets |

Ready examples to change and run on the page: [color waves](/playground#waves), [dissolve](/playground#dissolve), [a swarm](/playground#swarm) and [a rolling sea](/playground#sea).
