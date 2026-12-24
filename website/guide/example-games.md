# Example games

The `examples` folder of the repository has complete projects. Run them from the root of a source checkout, or play four of them [in the browser](/).

## Moonkeep

A platform game with one level, nine coins and a best time.

```sh
rook run examples/moonkeep
```

| File | Look here for |
| --- | --- |
| `main.rook` | Switching between title, level and pause with a scene stack |
| `kit.rook` | Loading assets once, shared actions, the saved record |
| `level.rook` | Jumping, tile collisions, enemies, sound and the camera |
| `screens.rook` | Title, pause menu and results |

It is the best project to copy from when you start a 2D game. [Read the source](https://github.com/Fanorisky/CastrelEngine/tree/main/examples/moonkeep).

## Neon Relay

A rhythm game about steering a courier through a course in time with the beat.

```sh
rook run examples/relay
```

It shows typed events, scheduled tasks, generated sound and a replay that plays a perfect run. The [walkthrough](/reference/relay) follows one beat through the code. [Read the source](https://github.com/Fanorisky/CastrelEngine/tree/main/examples/relay).

## Castrel Workshop

A small design tool with tabs, sliders, text fields and a live preview.

```sh
rook run examples/workshop
```

Use it to learn about [interfaces](/guide/ui), themes, focus and typed text. [Read the source](https://github.com/Fanorisky/CastrelEngine/tree/main/examples/workshop).

## Cloudstep Observatory

A 3D model viewer with a floating observatory.

```sh
rook run examples/gltf-gallery
```

It covers glTF models, lights, a panorama, particles and post effects. Drag to look around, turn the wheel to zoom, and press **F** for the effects. [Read the source](https://github.com/Fanorisky/CastrelEngine/tree/main/examples/gltf-gallery).

## Citadel

A castle made of about a hundred lines of code, without any asset files.

```sh
rook run examples/citadel.rook
```

It uses the [small 3D interface](/guide/3d-low-level) and works on every renderer. [Read the source](https://github.com/Fanorisky/CastrelEngine/blob/main/examples/citadel.rook).

## Pinfall

Marbles fall through a board of pegs. Box2D moves them and SQLite counts the points.

```sh
rook run examples/physics --offline --frozen --trust-plugins
```

It needs a compiler, because it uses [plugins](/guide/plugins). [Read the source](https://github.com/Fanorisky/CastrelEngine/tree/main/examples/physics).

## Small samples

Looking for one feature instead of a whole game? The [samples](/samples/) are short, and each page shows the running program with its complete source.
