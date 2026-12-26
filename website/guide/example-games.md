# Example games

The `examples` folder of the repository has complete projects. Run them from the root of a source checkout, or play them [in the browser](/showcase).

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

## Mercusuar

A stormy night in 3D. Ships only sail where the light of your lighthouse falls, and there is one lamp for six of them.

```sh
rook run examples/mercusuar
```

| File | Look here for |
| --- | --- |
| `night.rook` | The rules of the game without any drawing, and a test that plays a whole night |
| `view.rook` | A 3D scene with its own shaders, a sky, rain and bloom |
| `assets/sea.rksl` | Waves, moonlight, foam and the wake of ships |
| `art/` | The Python scripts that model everything and bake paint and light into the corners of the triangles |

The land and the harbor never move, so their light costs nothing while you play. [Read the source](https://github.com/Fanorisky/CastrelEngine/tree/main/examples/mercusuar).

## Lentera

Find a way through a dark cave with a lantern. Amber is solid only in the light and violet only in the dark, so sometimes you have to throw the lantern away.

```sh
rook run examples/lentera
```

| File | Look here for |
| --- | --- |
| `cave.rook` | A level that is made by code and checked by a test |
| `lantern.rook`, `hero.rook` | A lamp on a swinging chain, and a character that jumps well |
| `view.rook` | Every pass of the picture, and effects that switch off one by one |
| `assets/visible.rksl` | Soft shadows from a distance field |

Press **Esc** to switch the effects off one by one and see what each one costs. [Light and shadow in 2D](/guide/lighting-2d) explains the technique. [Read the source](https://github.com/Fanorisky/CastrelEngine/tree/main/examples/lentera).

## Bottle

A glass bottle that is half full. Drag it, turn it with two fingers, or tilt and shake the phone.

```sh
rook run examples/bottle
rook run examples/bottle --target android
```

One shader traces the light through glass and liquid, and the waves are a small simulation in Rook. It is the best place to see `game.motion`, `quality.Adaptive` and a canvas that fills phones of every shape. [Read the source](https://github.com/Fanorisky/CastrelEngine/tree/main/examples/bottle).

## Night Market

Light every lantern before the ghosts catch you, alone or with up to three friends.

```sh
rook run examples/nightmarket
```

To play together, start the server first. Then run the game twice and press **M** in both windows.

```sh
rook run examples/nightmarket/src/server.rook
```

For players on other computers, start the server with `-- 7777 0.0.0.0`, and the game with `-- ws://ADDRESS:7777`.

| File | Look here for |
| --- | --- |
| `rules.rook` | The game without any drawing. The server runs the same file |
| `room.rook` | A multiplayer room, and a test with two players |
| `main.rook` | A map from Tiled, two languages, a night shader with mist and smooth online movement |

It uses the packages `tilemaps`, `grid`, `locale` and `netplay`. [Read the source](https://github.com/Fanorisky/CastrelEngine/tree/main/examples/nightmarket).

## Shader Gallery

A field of 400 dancing blocks with effects for the whole screen. Keys 1 to 3 switch the effects, and **G** the glow of the blocks.

```sh
rook run examples/shaders
```

It joins [shaders](/guide/shaders-advanced#join-shaders) for the blocks and for the screen. Each block has its own color and rhythm, and all of them are one draw. [Read the source](https://github.com/Fanorisky/CastrelEngine/tree/main/examples/shaders).

## Swarm

A hundred thousand sparks follow the pointer while the left button is down.

```sh
rook run examples/swarm
```

A [kernel](/guide/shaders-kernels) moves the sparks and one call draws them. Where the graphics driver has compute shaders, two more kernels count the sparks and paint a glow behind them. Elsewhere the sparks draw trails into a render target. [Read the source](https://github.com/Fanorisky/CastrelEngine/tree/main/examples/swarm).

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

## Bridge

Two buttons that share a text and show a notification on Android, with a small [Java class](/guide/android-java).

```sh
rook run examples/bridge --target android
```

[Read the source](https://github.com/Fanorisky/CastrelEngine/tree/main/examples/bridge).

## Small samples

Looking for one feature instead of a whole game? The [samples](/samples/) are short, and each page shows the running program with its complete source.
