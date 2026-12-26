# RKSL reference

RKSL, the Rook Shading Language, looks like Rook, with fixed types and no strings, classes or recursion. The [shader guide](/guide/shaders) introduces it with examples.

## Declarations and statements

| Part | Rules |
| --- | --- |
| Types | `Bool`, `Int`, `Float`, `Vec2` to `Vec4`, `Mat2` to `Mat4`, `Sampler2D`, `SamplerCube`, `Channel` to `Channel3` |
| `struct Name { a: Float, b: Vec2 }` | Several values together. Create one with `Name(1, uv)` |
| `Vec4[16]`, `[1, 2, 3]` | An array with a fixed length, which `list.length` returns. An index outside it uses the nearest element. Uniform arrays have room for 128 vectors |
| `uniform name: Type = value` | A value from the game. Without a default it starts at 0. Up to 64, with 8 images |
| `varying name: Type` | A `Float` or vector from the vertex stage. Up to 8 |
| `option name: Type = value` | A `Bool`, or an `Int` with a range such as `in 1..9`. See [variants](/guide/shaders-advanced#variants) |
| `instance name: Type = value` | A `Float` or vector for [each object](/guide/shaders-advanced#values-for-each-object) |
| `shared name: Type = value` | A value for the [next shader of a stack](/guide/shaders-advanced#share-values) |
| `buffer name: [Type]` | Elements that the game or a [kernel](/guide/shaders-kernels) wrote |
| `const NAME = value` | A fixed value |
| `engine.instance` | The number of the copy in `drawMany` |
| `engine.time`, `engine.delta`, `engine.canvas` | Seconds since the start, seconds since the last frame, and the canvas size in pixels |
| `fn name(x: Float) -> Float` | A helper for both stages |
| Statements | `let`, `var`, `if`, `while`, `for i in 0..8`, `break`, `continue`, `return` and, in the fragment stage, `discard` |
| Numbers | A literal such as `2` fits `Int` and `Float`. Convert variables with `float(n)` and `int(x)` |
| Vectors | `v.xy`, `v.rgb`, `v[0]`, and `Vec4(v.rgb, 1)` |

## Functions

| Kind | Functions |
| --- | --- |
| Images | `sample(image, uv)`, `textureSize(image)` |
| Numbers | `abs`, `sign`, `floor`, `ceil`, `round`, `fract`, `mod`, `min`, `max`, `clamp`, `saturate`, `mix`, `step`, `smoothstep`, `select(condition, yes, no)` |
| Curves | `sin`, `cos`, `tan`, `asin`, `acos`, `atan`, `atan2`, `pow`, `exp`, `log`, `sqrt`, `inverseSqrt` |
| Vectors | `length`, `distance`, `dot`, `cross`, `normalize`, `reflect`, `refract`, `transpose`, `inverse`, `determinant` |
| Neighbor pixels | `ddx`, `ddy`, `fwidth`, in the fragment stage |

## Inputs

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

## Built-in modules

[Import](/guide/shaders-advanced#modules) them by name, without quotes.

| Module | Functions |
| --- | --- |
| `noise` | `random`, `random2`, `value`, `gradient`, `fbm(p, octaves)`, `cells` |
| `color` | `luminance`, `saturation`, `contrast`, `shiftHue`, `toHsv`, `fromHsv`, `toLinear`, `fromLinear` |
| `sdf` | `circle`, `box`, `roundedBox`, `line`, `ring`, `join`, `cut`, `joinSmooth`, `cover` |
| `easing` | `easeIn`, `easeOut`, `easeInOut`, `back`, `bounce`, `pulse` |

## Read single channels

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
