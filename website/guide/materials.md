# Materials

A material describes how the surface of a 3D object looks and reacts to light.

<LiveSample id="materials" />

## Create a material

| Function | Result |
| --- | --- |
| `material.pbr(color, roughness, metallic)` | A surface that reacts to light |
| `material.flat(color)` | A plain color that ignores light |

Roughness goes from 0 (polished) to 1 (chalk). Metallic is usually 0 or 1.

| Surface | Roughness | Metallic |
| --- | --- | --- |
| Clay, cloth, soil | 0.9 | 0 |
| Wood | 0.7 | 0 |
| Plastic | 0.4 | 0 |
| Wet or glazed | 0.15 | 0 |
| Brushed steel | 0.45 | 1 |
| Gold, chrome | 0.15 | 1 |

## Add properties

The methods return the material, so you can chain them.

```rook
import game
import three
import three.material as material
import three.mesh as mesh
import three.scene as scene

class Shelf extends App {
    var world: scene.World = scene.World()

    override fn init() {
        let looks = [
            material.pbr(0xffc877, 0.2, 1),
            material.pbr(0xffffff, 0.9, 0).baseMap(texture("tiles.png")),
            material.pbr(0x203040, 0.5, 0).glow(0x34d1ff, 2),
            material.pbr(0x9fd8ff, 0.1, 0).transparent(0.4)
        ]
        for i in 0..looks.length {
            let ball = this.world.addChild(mesh.sphere(32, 20))
            ball.position = Vec3((i - 1.5) * 1.3, 0, 0)
            ball.setMaterial(looks[i])
        }
        this.world.camera.eye = Vec3(0, 0.6, -4)
    }

    override fn draw() {
        clear(0)
        this.world.draw()
    }
}

fn main() { run(Shelf(), 640, 360, "Shelf", 2) }
```

| Method | Effect |
| --- | --- |
| `tint(color)` | Multiply the surface with a color |
| `baseMap(image)` | Wrap an image around the mesh. Use white as the color to keep it unchanged |
| `surface(roughness, metallic)` | Change both values |
| `glow(color, strength)` | Shine in the dark. It does not light other objects |
| `transparent(alpha)` | See-through, from 0 to 1 |
| `shade(shader)` | Draw with a [custom shader](/guide/shaders#a-shader-for-3d-objects) |
| `mask(cutoff)` | Cut out pixels whose alpha is below the cutoff, for leaves and fences |

Prefer `mask` to `transparent` where you can. Cut-out objects always sort correctly, and they cast shadows with [OpenGL](/guide/performance#renderers).

## Image maps

Set these fields to images loaded with `texture`. They need [OpenGL](/guide/performance#renderers).

| Field | Contents |
| --- | --- |
| `normalMap` | Small bumps. `normalScale` sets their strength |
| `surfaceMap` | Roughness in green and metallic in blue, as in glTF. Multiplied with the material's values, so set both to 1 to use the image as it is |
| `emissiveMap` | Glowing areas. Multiplied with the glow color, so also call `glow(0xffffff, 1)` |
| `occlusionMap` | Soft shading in corners, in red |

`repeat` tiles all images, for example `repeat = 8` for a large floor. `castsShadow = false` leaves an object out of the shadows.

## Sides, depth and order

These settings are for effects that go beyond a normal object. They work with both renderers.

| Method or field | Effect |
| --- | --- |
| `singleSided()` | Leave out faces that point away. This saves work for closed shapes |
| `cull` | `material.BACK` or `material.FRONT` faces to leave out, or `material.NONE` |
| `onTop()` | Draw in front of everything, for markers |
| `order` | Draw later than objects with a lower number |
| `depthTest` | When to draw compared to what is there, for example `material.GREATER` for only the hidden parts |
| `depthWrite` | `false` does not hide what is drawn later |
| `paint` | `false` draws no color, only depth and stencil |

The stencil holds a small number for each pixel. One object writes it, and others only draw where it matches. This portal shows its inside only through its frame:

```rook
import game
import three
import three.material as material
import three.mesh as mesh
import three.scene as scene

class Portal extends App {
    var world: scene.World = scene.World()

    override fn init() {
        let window = this.world.addChild(mesh.plane())
        window.rotation.x = -1.57
        window.scale = Vec3(2, 1, 3)
        let hole = material.flat(0).writeStencil(1)
        hole.paint = false
        hole.depthWrite = false
        window.setMaterial(hole)

        let inside = this.world.addChild(mesh.sphere(32, 20))
        inside.position = Vec3(0.6, 0, 1)
        inside.setMaterial(material.pbr(0xffa03a, 0.4, 0).readStencil(material.EQUAL, 1))
    }

    override fn draw() {
        clear(0)
        this.world.draw()
    }
}

fn main() { run(Portal(), 640, 360, "Portal", 2) }
```

## Outlines

`three.outline` draws a line around an object and its children, for example when the pointer is over it.

```rook
import game
import three
import three.mesh as mesh
import three.outline as outline
import three.ray as ray
import three.scene as scene

class Shelf extends App {
    var world: scene.World = scene.World()
    var picker: ray.Picker = ray.Picker(scene.World())

    override fn init() {
        for i in 0..4 {
            let ball = this.world.addChild(mesh.sphere(32, 20))
            ball.position.x = i * 1.5 - 2.25
        }
        this.picker = ray.Picker(this.world)
    }

    override fn update(dt: Float) {
        let old = this.picker.hover
        this.picker.update()
        if old.found { outline.hide(old.node) }
        if this.picker.hover.found { outline.show(this.picker.hover.node, 0xffe070, 3) }
    }

    override fn draw() {
        clear(0)
        this.world.draw()
    }
}

fn main() { run(Shelf(), 640, 360, "Shelf", 2) }
```

The width is in units of the canvas at every distance. `outline.show(node, color, width, true)` also shows the line through walls. Outlines need [OpenGL](/guide/performance#renderers), and they follow the mesh without the changes of a surface shader.

## Metals look dark?

Metals have no soft color of their own, only what they mirror. Let them [reflect the sky or a panorama](/guide/sky#reflections). Without OpenGL, raise the roughness, lower the metallic value to about 0.5, or add [lights](/guide/lights) from several sides.
