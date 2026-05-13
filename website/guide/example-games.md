# Example games

The `examples` folder of the repository has complete projects. Run them from the root of a source checkout, or play four of them [in the browser](/).

## Shader Gallery

A field of 400 dancing blocks with effects for the whole screen. Keys 1 to 3 switch the effects, and **G** the glow of the blocks.

```sh
rook run examples/shaders
```

It joins [shaders](/guide/shaders#join-shaders) for the blocks and for the screen. Each block has its own color and rhythm, and all of them are one draw. [Read the source](https://github.com/Fanorisky/CastrelEngine/tree/main/examples/shaders).

## Swarm

A hundred thousand sparks follow the pointer while the left button is down.

```sh
rook run examples/swarm
```

A [kernel](/guide/shaders#kernels) moves the sparks and one call draws them. Where the graphics driver has compute shaders, two more kernels count the sparks and paint a glow behind them. [Read the source](https://github.com/Fanorisky/CastrelEngine/tree/main/examples/swarm).

## Pinfall

Marbles fall through a board of pegs. Box2D moves them and SQLite counts the points.

```sh
rook run examples/physics --offline --frozen --trust-plugins
```

It needs a compiler, because it uses [plugins](/guide/plugins). [Read the source](https://github.com/Fanorisky/CastrelEngine/tree/main/examples/physics).

## Small samples

Looking for one feature instead of a whole game? The [samples](/samples/) are short, and each page shows the running program with its complete source.
