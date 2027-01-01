# Example games

The `examples` folder of the repository has complete projects. Run them from the root of a source checkout, or play them [in the browser](/showcase).

## Mercusuar

A stormy night in 3D. Ships only sail where the light of your lighthouse falls, and there is one lamp for six of them.

```sh
rook run examples/mercusuar
```

| File | Look here for |
| --- | --- |
| `night.rk` | The rules of the game without any drawing, and a test that plays a whole night |
| `view.rk` | A 3D scene with its own shaders, a sky, rain and bloom |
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
| `cave.rk` | A level that is made by code and checked by a test |
| `lantern.rk`, `hero.rk` | A lamp on a swinging chain, and a character that jumps well |
| `view.rk` | Every pass of the picture, and effects that switch off one by one |
| `assets/visible.rksl` | Soft shadows from a distance field |

Press **Esc** to switch the effects off one by one and see what each one costs. Press **F1** or tap with three fingers to [change the jump, the gravity and the reach of the lamp](/guide/debugging#tune-values-while-you-play). [Light and shadow in 2D](/guide/lighting-2d) explains the technique. [Read the source](https://github.com/Fanorisky/CastrelEngine/tree/main/examples/lentera).

## Chess

A full game of chess for two people on one screen. Tap or drag a piece and its legal moves light up.

```sh
rook run examples/chess
```

| File | Look here for |
| --- | --- |
| `board.rk` | The rules, move names and undo, without any drawing |
| `main.rk` | Input by tap and by drag, and a layout for wide and tall screens |
| `tests/chess.rk` | Move generation checked against published counts |

Press **T** to turn the board toward the player whose move it is, **U** to take a move back and **N** for a new game. [Read the source](https://github.com/Fanorisky/CastrelEngine/tree/main/examples/chess).

## Bestiary

A picture book of creatures. Everything about them, even how they look, comes from one file of the CastleDB editor.

```sh
rook run examples/bestiary --watch
```

Change a color, the number of eyes or a trait in `assets/bestiary.cdb` while it runs, and the page follows. [Data tables](/guide/tables#edit-the-data-in-castledb) explains how. [Read the source](https://github.com/Fanorisky/CastrelEngine/tree/main/examples/bestiary).

## Spritebake

Not a game but a tool. It draws the animations of a 3D model as pixel art and packs them into a sprite sheet.

```sh
rook run examples/spritebake --renderer gl -- examples/spritebake/assets/hero.glb -o hero --once slash
```

`bake.rk` is a library that other tools can use, and `main.rk` the command. [Passes and pixels](/guide/passes) explains the parts of the engine behind it. [Read the source](https://github.com/Fanorisky/CastrelEngine/tree/main/examples/spritebake).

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
