# Shaders in depth

These features help when a game has more than a few [shaders](/guide/shaders): combine them, feed them different values and test them.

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

Join it with `flash.rksl` from the [shader guide](/guide/shaders#a-shader-for-sprites).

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
