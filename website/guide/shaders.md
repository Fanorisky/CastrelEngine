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
| `setInstanceFloat` and others | Set a value [for the next shape only](#values-for-each-object) |
| `use()` | Draw 2D shapes with this shader. `shader.reset()` returns to the default |
| `apply()` | Redraw the whole canvas. See [below](#a-shader-for-the-whole-screen) |
| `prepare()` | Compile the current [variant](#variants) now, such as while loading |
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

## Join shaders

`shader.stack` joins shaders of the same kind. Each one gets the result of the one before as `input.pixel`, or as `input.surface` in 3D.

```rksl
// fade.rksl
import noise

shader Fade {
    uniform amount: Float = 0.5

    fragment fn main(input: SpriteInput) -> Vec4 {
        if noise.value(input.position / 4) < amount { discard }
        return input.pixel
    }
}
```

```rook
import game
import game.graphics as gfx
import game.shader as shader

class Ghost extends App {
    var hero: Int = 0
    var flash: [shader.Shader] = []
    var look: [shader.Shader] = []
    var time: Float = 0

    override fn init() {
        this.hero = texture("sprites.png")
        this.flash = [shader.load("flash.rksl")]
        this.look = [shader.stack([this.flash[0], shader.load("fade.rksl")])]
    }

    override fn update(dt: Float) { this.time += dt }

    override fn draw() {
        clear(0x171633)
        this.flash[0].setFloat("amount", 0.5 + sin(this.time * 6) / 2)
        gfx.push()
        this.look[0].use()
        blit(this.hero, 0, 0, 24, 24, 136, 66, 2, false)
        gfx.pop()
    }
}

fn main() { run(Ghost(), 320, 180, "Ghost", 3) }
```

The values stay on the shaders you joined, so `flash` still controls its part. The joined shader runs as one program and costs about as much as the same effects written in one file.

| Kind | How the layers connect |
| --- | --- |
| Sprites | Later layers start from `input.pixel`. Moved corners add up |
| 3D objects | Later layers start from `input.surface`. A layer that returns `Vec4` must be the last |
| Screen | As sprites. A later layer that calls `sample(texture, uv)` reads the finished result of the layers before, which needs another pass |

A stack holds up to 8 shaders. A combination that cannot work stops at `shader.stack` with a message such as `plain.rksl:4:23: 'Plain' would hide the result of 'Flash'. Start from input.pixel`. Check it without starting the game with `rkslc stack flash.rksl fade.rksl`.

### Share values

A `shared` value goes from one shader of the stack to the next. Each shader that uses it declares it with the same type.

```rksl
// heat.rksl
shader Heat {
    shared heat: Float
    fragment fn main(input: SpriteInput) -> Vec4 {
        heat = 1 - input.uv.y
        return input.pixel
    }
}
```

```rksl
// burn.rksl
shader Burn {
    shared heat: Float = 0
    fragment fn main(input: SpriteInput) -> Vec4 {
        return Vec4(input.pixel.rgb + Vec3(heat, heat * 0.4, 0), input.pixel.a)
    }
}
```

With a default, a shader also works alone. Without one, `shader.stack` reports a value that is read before an earlier shader has written it. A `shared varying` is written in the vertex stage and read in the fragment stage. Screen shaders that end up in different passes cannot share values.

## Values for each object

An `instance` value belongs to the shape or object that is being drawn. Thousands of them can differ and still be one draw.

```rksl
// sway.rksl
shader Sway {
    instance phase: Float
    vertex fn main(input: SpriteVertex) -> Vec2 {
        return input.position + Vec2(sin(engine.time * 2 + phase) * (1 - input.uv.y) * 4, 0)
    }
    fragment fn main(input: SpriteInput) -> Vec4 { return input.pixel }
}
```

In 2D, call `sway.setInstanceFloat("phase", x)` before each shape. The value stays until you change it or call `resetInstance()`. In 3D, give the value to the node with `node.setInstance("phase", [x])`. All instance values together have room for four `Vec4`.

## Variants

An `option` is fixed when the program is compiled. Code behind an option that is off costs nothing.

```rksl
// blur.rksl
shader Blur {
    uniform texture: Sampler2D
    option taps: Int = 5 in 1..16
    option gray: Bool = false

    fragment fn main(input: ScreenInput) -> Vec4 {
        var sum = Vec4(0)
        for i in 0..taps { sum += sample(texture, input.uv + Vec2(float(i) / engine.canvas.x, 0)) }
        sum /= float(taps)
        if gray { return Vec4(Vec3(dot(sum.rgb, Vec3(0.3, 0.6, 0.1))), 1) }
        return sum
    }
}
```

Set options like uniforms, with `setInt("taps", 9)` and `setBool("gray", true)`. The first use of a variant compiles it. Call `prepare()` earlier to avoid a pause in the game.

## Kernels

A kernel calculates on the graphics card without drawing. It changes each element of a buffer, and a shader can then draw them.

```rksl
// fall.rksl
kernel Fall {
    struct Drop { position: Vec2, speed: Float }
    uniform size: Vec2

    compute fn main(drop: Drop, index: Int) -> Drop {
        var next = drop
        next.position.y += drop.speed * engine.delta
        if next.position.y > size.y { next.position.y = 0 }
        return next
    }

    test "a drop falls" {
        size = Vec2(320, 180)
        engine.delta = 0.5
        let after = run([Drop(Vec2(4, 10), 60)])
        assert(after[0].position == Vec2(4, 40))
    }
}
```

```rksl
// drops.rksl
shader Drops {
    struct Drop { position: Vec2, speed: Float }
    buffer drops: [Drop]

    vertex fn main(input: SpriteVertex) -> Vec2 {
        return input.position + drops[engine.instance].position
    }
    fragment fn main(input: SpriteInput) -> Vec4 { return input.color }
}
```

```rook
import game
import game.shader as shader

const COUNT = 20000

fn main() {
    window(320, 180, "Rain", 3)
    let fall = shader.load("fall.rksl")
    let look = shader.load("drops.rksl")
    let drops = fall.createBuffer(COUNT)
    let start: [Float] = []
    for i in 0..COUNT {
        for value in [random() * 320, random() * 180, 60 + random() * 90] { start.push(value) }
    }
    drops.write(start)
    fall.setVec2("size", 320, 180)
    look.setBuffer("drops", drops)
    while running() {
        clear(0x101828)
        if shader.supported() { fall.run(drops) }
        look.drawMany(0, COUNT, 1, 4, 0x88bbff)
        present()
    }
}
```

| Call | |
| --- | --- |
| `kernel.createBuffer(count)` | Elements for the kernel to change. They start at zero |
| `shader.createBuffer(count, "drops")` | Elements for a `buffer` that the shader or kernel declares |
| `buffer.write(values, first)` | Replace elements, with the numbers of each one after another. A `Bool` is 0 or 1 |
| `buffer.read()` | Copy all elements back. The game waits for the graphics card, so do not call it in every frame |
| `shader.setBuffer("drops", buffer)` | Let a shader or another kernel read the buffer |
| `kernel.run(buffer)` | Change every element once |
| `shader.drawMany(image, count, width, height)` | Draw copies in one call. `engine.instance` is the number of the copy. Image 0 is a plain rectangle |

In 3D, `drawMany` of `GpuScene3D` draws copies of a mesh with the shader of its material.

A kernel can read other buffers and images. It sees every element as it was before `run`, so the order does not matter. An element has room for eight `Vec4`, and a shader reads up to two buffers. Elements outside a buffer read as the nearest one, and `drops.length` is the number of elements.

Kernels work in browsers and on Android too. The software renderer runs them on the CPU, which is slow, and does not draw copies. Graphics cards round differently, so do not base the rules of a multiplayer game on the results. When Android discards the graphics of a game in the background, a buffer returns to what the game last wrote.

### Kernels with workgroups

A kernel with a size after `compute` decides itself what to write. It needs OpenGL 4.3 or ES 3.1, which macOS and browsers do not have.

```rksl
// histogram.rksl
kernel Histogram {
    uniform source: Sampler2D
    buffer mut bins: [Int]

    compute(8, 8) fn main(input: ComputeInput) {
        let light = sample(source, input.uv).r
        atomicAdd(bins[int(light * 15.99)], 1)
    }

    test "counts pixels" {
        source = image(2, 1, [Vec4(0), Vec4(1)])
        bins = [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]
        dispatch(8, 8)
        assert(bins[0] == 32 && bins[15] == 32)
    }
}
```

```rook
import game
import game.shader as shader

fn main() {
    shader.enableCompute()
    window(320, 180, "Histogram", 3)
    if !shader.supports("compute") { print("No compute shaders here"); return }
    let count = shader.load("histogram.rksl")
    let bins = count.createBuffer(16)
    count.setTexture("source", texture("sprites.png"))
    count.setBuffer("bins", bins)
    count.dispatch(128, 64)
    print(bins.read()[0])
}
```

Call `enableCompute()` before `window`. Where the driver has no compute shaders, the game opens as usual and `supports("compute")` is `false`. `dispatch(width, height, depth)` runs the kernel for every cell of a grid, in groups of the size you gave.

| In the kernel | |
| --- | --- |
| `input.x`, `input.y`, `input.z`, `input.index`, `input.uv` | The cell, its number and its center from 0 to 1 |
| `input.width`, `input.height`, `input.depth` | The size of the grid |
| `input.group`, `input.local` | The number of the group, and the number within the group |
| `buffer mut name: [Type]` | A buffer to read and write. Up to four buffers |
| `image mut name` | An image to write with `store(name, x, y, color)`. Set it with `setImage`. Up to four |
| `workgroup name: Type` | A variable that the group shares. It starts at zero |
| `barrier()` | Wait until the whole group is here. The grid must then be a multiple of the group size |
| `atomicAdd`, `atomicMin`, `atomicMax`, `atomicAnd`, `atomicOr`, `atomicXor`, `atomicExchange` | Change an `Int` of a buffer or workgroup safely, and return the old value |

`shader.createImage(width, height)` makes an image that a kernel writes and the game draws like a texture. Writes outside a buffer or image do nothing. Each `dispatch` sees everything the one before wrote.

Two cells that write one element without an atomic function give different results on each graphics card. `rkslc test` finds this and stops with `two invocations use one number`. A group has up to 128 cells.

## Modules

Put shared code in a module and import it with a path relative to the file.

```rksl
// lib/light.rksl
module light {
    const WARM = Vec3(1, 0.8, 0.6)
    struct Lamp { place: Vec2, radius: Float }

    fn glow(lamp: Lamp, at: Vec2) -> Float {
        return 1 - smoothstep(0, lamp.radius, distance(lamp.place, at))
    }

    test "the light fades to zero" {
        let lamp = Lamp(Vec2(0), 10)
        assert(glow(lamp, Vec2(0)) == 1)
        assert(near(glow(lamp, Vec2(20, 0)), 0))
    }
}
```

After `import "lib/light.rksl"`, write `light.glow(light.Lamp(place, 40), input.position)`. Add `as name` to choose another name. Four modules are built in and need no quotes.

| Module | Functions |
| --- | --- |
| `noise` | `random`, `random2`, `value`, `gradient`, `fbm(p, octaves)`, `cells` |
| `color` | `luminance`, `saturation`, `contrast`, `shiftHue`, `toHsv`, `fromHsv`, `toLinear`, `fromLinear` |
| `sdf` | `circle`, `box`, `roundedBox`, `line`, `ring`, `join`, `cut`, `joinSmooth`, `cover` |
| `easing` | `easeIn`, `easeOut`, `easeInOut`, `back`, `bounce`, `pulse` |

`rkslc --library noise` prints the source of a module.

## Test a shader

`rkslc test lib/light.rksl` runs the `test` blocks of a file on the CPU, without a window or graphics driver.

| In a test | |
| --- | --- |
| `assert(condition)` | Fails with the line and both values |
| `near(a, b, tolerance)` | Compares numbers and vectors. The tolerance is `0.0001` unless you give one |
| `vertex(input)`, `fragment(input)` | Run a stage, such as `fragment(SpriteInput(uv, color, position, pixel))` |
| `run(elements)`, `dispatch(width, height, depth)` | Run a kernel. `run` returns the new elements |
| `pixel(image, x, y)` | What a kernel wrote to an `image mut` |
| `discarded()` | Whether the last `fragment` ended with `discard` |
| `image(width, height, pixels)` | An image for a `Sampler2D`, from an array of `Vec4` |

A test can set uniforms, options, instance values and `engine.time` with `=`. A division by zero, the root of a negative number and similar mistakes fail the test, because graphics cards give different results for them. Images are read without smoothing, cube images are white, and `ddx` and `ddy` need a real graphics card.

`rkslc cost blur.rksl` counts the image samples and calculations for each pixel. Add `--option taps=9` for another variant, and `--max-samples 16` to fail in a build when a shader gets too expensive.

## Checked names

`rkslc bind flash.rksl --assets . -o src/shaders.rook` writes a Rook class for each shader. The Rook compiler then finds wrong names and types.

```rook ignore
import shaders

let flash = shaders.loadFlash()
flash.setAmount(0.5)
flash.use()
```

Run it again after changing a shader, or add `--check` in a build to fail when the file is old.

## The language

RKSL looks like Rook, with fixed types and no strings, classes or recursion.

| Part | Rules |
| --- | --- |
| Types | `Bool`, `Int`, `Float`, `Vec2` to `Vec4`, `Mat2` to `Mat4`, `Sampler2D`, `SamplerCube`, `Channel` to `Channel3` |
| `struct Name { a: Float, b: Vec2 }` | Several values together. Create one with `Name(1, uv)` |
| `Vec4[16]`, `[1, 2, 3]` | An array with a fixed length, which `list.length` returns. An index outside it uses the nearest element. Uniform arrays have room for 128 vectors |
| `uniform name: Type = value` | A value from the game. Without a default it starts at 0. Up to 64, with 8 images |
| `varying name: Type` | A `Float` or vector from the vertex stage. Up to 8 |
| `option name: Type = value` | A `Bool`, or an `Int` with a range such as `in 1..9`. See [variants](#variants) |
| `instance name: Type = value` | A `Float` or vector for [each object](#values-for-each-object) |
| `shared name: Type = value` | A value for the [next shader of a stack](#share-values) |
| `buffer name: [Type]` | Elements that the game or a [kernel](#kernels) wrote |
| `const NAME = value` | A fixed value |
| `engine.instance` | The number of the copy in `drawMany` |
| `engine.time`, `engine.delta`, `engine.canvas` | Seconds since the start, seconds since the last frame, and the canvas size in pixels |
| `fn name(x: Float) -> Float` | A helper for both stages |
| Statements | `let`, `var`, `if`, `while`, `for i in 0..8`, `break`, `continue`, `return` and, in the fragment stage, `discard` |
| Numbers | A literal such as `2` fits `Int` and `Float`. Convert variables with `float(n)` and `int(x)` |
| Vectors | `v.xy`, `v.rgb`, `v[0]`, and `Vec4(v.rgb, 1)` |

| Functions | |
| --- | --- |
| Images | `sample(image, uv)`, `textureSize(image)` |
| Numbers | `abs`, `sign`, `floor`, `ceil`, `round`, `fract`, `mod`, `min`, `max`, `clamp`, `saturate`, `mix`, `step`, `smoothstep`, `select(condition, yes, no)` |
| Curves | `sin`, `cos`, `tan`, `asin`, `acos`, `atan`, `atan2`, `pow`, `exp`, `log`, `sqrt`, `inverseSqrt` |
| Vectors | `length`, `distance`, `dot`, `cross`, `normalize`, `reflect`, `refract`, `transpose`, `inverse`, `determinant` |
| Neighbor pixels | `ddx`, `ddy`, `fwidth`, in the fragment stage |

The type of the fragment input decides what the shader is for.

| Input | Fields |
| --- | --- |
| `SpriteVertex` | `position` on the canvas, `uv`, `color`. Return the new position as `Vec2` |
| `SpriteInput` | `uv`, `color`, `position`, `pixel` |
| `SurfaceVertex` | `position` and `normal` in the world, `uv`, `local`. Return the new world position as `Vec3` |
| `SurfaceInput` | `position`, `normal`, `uv`, `eye` and the material as `surface` |
| `Surface` | `color`, `alpha`, `normal`, `roughness`, `metallic`, `emission` |
| `ScreenInput` | `uv` and `position`, both from the top left corner, and `pixel` |

Colors inside a `Surface` are linear light. All other colors are the ones you see.

### Read single channels

One image can hold several gray images. A `Channel` reads one of its components as a `Float`, and `Channel2` and `Channel3` read vectors. The game chooses which.

```rksl
// wet.rksl
shader Wet {
    uniform mask: Channel
    fragment fn main(input: SpriteInput) -> Vec4 {
        return Vec4(input.pixel.rgb * (1 - sample(mask, input.uv) * 0.5), input.pixel.a)
    }
}
```

`wet.setChannel("mask", image, "a")` reads the alpha. Channels that read the same image share it, so they count as one of the eight images.

## Edit while the game runs

With `rook run --watch`, a saved `.rksl` file replaces the shader in the running game. Changes in imported files count too. A file with an error keeps the last working version, and the terminal names the line.

```text
[castrel] keeping asset flash.rksl: flash.rksl:7:16: 'main' needs Vec4, not Vec3
```

The SDK includes the compiler as `rkslc`. `rkslc flash.rksl` checks a file, and `rkslc flash.rksl --reflect` lists its uniforms. `rook build` compiles all shaders for web and Android games and stops at the first error.
