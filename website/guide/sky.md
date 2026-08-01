# Sky, fog and shadows

The sky colors the background and lights the scene. Fog and the sun's shadows are set in the same place.

<LiveSample id="shadows" />

## Environment

`world.sky` starts with a simple gradient. An `Environment` adds methods to configure it.

```rook
import game
import three
import three.environment as environment
import three.material as material
import three.mesh as mesh
import three.scene as scene

class Morning extends App {
    var world: scene.World = scene.World()
    var sky: environment.Environment = environment.Environment()

    override fn init() {
        this.sky.gradient(0x4f86c6, 0xf3d9b0)
        this.sky.sun = Vec3(-0.5, 0.6, -0.4)
        this.sky.shadows(2048, 10, 0.35)
        this.sky.linearFog(10, 45, 0xf3d9b0)
        this.world.sky = this.sky

        let ground = this.world.addChild(mesh.plane())
        ground.scale = Vec3(100, 1, 100)
        ground.setMaterial(material.pbr(0x8fae72, 0.9, 0))
        for i in 0..8 {
            let post = this.world.addChild(mesh.cylinder(12))
            post.position = Vec3((i % 2) * 4 - 2, 1, i * 4)
            post.scale = Vec3(0.4, 2, 0.4)
        }
    }

    override fn draw() {
        clear(0)
        this.world.draw()
    }
}

fn main() { run(Morning(), 640, 360, "Morning", 2) }
```

| Method or field | Effect |
| --- | --- |
| `gradient(top, horizon)` | A sky with two colors |
| `skybox(image)` | A panorama around the scene |
| `sun`, `light`, `intensity` | Direction, color and strength of the [sun](/guide/lights#the-sun) |
| `ambient` | Light from all sides |
| `background` | `false` keeps what you drew before the world, such as a color from `clear` |

A panorama is one image that is twice as wide as it is high, called equirectangular by most tools.

## Reflections

<LiveSample id="reflections" />

Without help, metal looks dark, because it only shows what is around it. These methods of `Environment` add that. They need [OpenGL](/guide/performance#renderers).

| Method | Effect |
| --- | --- |
| `surround(path)` | Shows a panorama and lights the scene with it |
| `reflect(strength)` | Lights the scene with the sky or panorama that is already there |
| `mirror(strength)` | Smooth surfaces also show other objects |
| `darkCorners(strength, radius)` | Corners and gaps smaller than the radius get darker |

```rook
import game
import three
import three.environment as environment
import three.material as material
import three.mesh as mesh
import three.scene as scene

class Trophy extends App {
    var world: scene.World = scene.World()

    override fn init() {
        let sky = environment.Environment()
        sky.surround("studio.hdr")
        sky.highRange(environment.FILMIC)
        sky.darkCorners()
        sky.noFog()
        this.world.sky = sky
        let ring = this.world.addChild(mesh.torus(64, 24, 0.2))
        ring.setMaterial(material.pbr(0xffd28a, 0.2, 1))
        ring.rotation.x = 1.2
        this.world.camera.eye = Vec3(0, 1, -3)
    }

    override fn draw() {
        clear(0)
        this.world.draw()
    }
}

fn main() { run(Trophy(), 640, 360, "Trophy", 2) }
```

- Panoramas can be PNG, JPEG or **HDR** files, the format of Radiance. HDR keeps how bright lamps and windows are, so they shine in reflections too.
- The light of the panorama replaces `ambient`. The sun and lamps still add to it, and `intensity = 0` turns the sun off.
- The roughness of a [material](/guide/materials) decides how blurred its reflections are.
- `mirror` only knows what is in the picture. What is behind the camera or behind another object comes from the panorama.
- `reflect` prepares the light again whenever the colors of the sky or the panorama change. Do not change them in every frame on a phone.
- `mirror` and `darkCorners` cost about as much as one or two full screens each. Try them on a real phone first.

## Bright light

<LiveSample id="tone-mapping" />

A screen shows only a small range of brightness. With `hdr`, Castrel collects the light of a scene with a much larger range first and then develops it, like a camera does. Bright colors keep their character, and lamps can glow. All of this needs [OpenGL](/guide/performance#renderers).

| Method or field | Effect |
| --- | --- |
| `highRange(curve, exposure)` | Turns it on. A larger exposure makes the picture brighter |
| `glow(strength, threshold)` | Turns it on and lets places shine that are brighter than the threshold |
| `toneCurve` | How light becomes color |

| Curve | Look |
| --- | --- |
| `environment.SOFT` | The same as without it |
| `environment.FILMIC` | More contrast, and bright colors that turn white |
| `environment.NEUTRAL` | Keeps the colors of your materials |
| `environment.LINEAR` | Nothing, so bright places are cut off |

The settings stay in the sky when the graphics card has no such range, and the picture is drawn as usual. `environment.hdrSupported()` tells. On phones it costs about as much as one more screen of pixels, and the glow a bit more.

This glow reads the real brightness, so it suits lamps and fire. The one of [post effects](/guide/effects) works on the finished picture, including 2D drawing.

## Sharp and calm textures

`textureFilter` changes how materials read their images in the distance.

| Value | Effect |
| --- | --- |
| 0 | As they are. A tiled floor flickers far away |
| 1 | Smaller versions in the distance, which are calm and also faster |
| 2 to 16 | The same, but floors stay sharp at a low angle. 4 is a good start |

## Fog

<LiveSample id="fog" />

| Method | Fog |
| --- | --- |
| `linearFog(start, end, color)` | Starts at one distance and is solid at the other |
| `exponentialFog(density, color)` | Gets thicker with distance. Try 0.01 to 0.1 |
| `noFog()` | None |

A new sky has a trace of fog, which you can remove with `noFog()`. The fog color is also the color of the horizon, so that far objects blend into the sky. Fog hides the edge of a level, and with `maxDistance` on your objects it also saves work.

## Shadows

`shadows(size, radius, bias)` controls the shadows of the sun. They need [OpenGL](/guide/performance#renderers).

- **size** is the resolution, a power of two from 128 to 4096. 0 turns shadows off.
- **radius** is the area with shadows, in units around the camera's `target`. A smaller area gives sharper shadows.
- **bias** removes dark stripes on lit surfaces. If shadows float away from their objects, lower it.

In a large level, one picture of the shadows is either sharp or large. `farShadows(distance, cascades)` uses two to four pictures instead: sharp ones near the camera, and others up to that distance from it. Each one draws the objects again.

If shadows are missing, check that the camera's target is near your objects. The area moves with it.
