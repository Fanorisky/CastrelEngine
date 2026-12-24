# Sky, fog and shadows

The sky colors the background, lights the scene and appears in reflections. Fog and the sun's shadows are set in the same place.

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

If shadows are missing, check that the camera's target is near your objects. The area moves with it.
