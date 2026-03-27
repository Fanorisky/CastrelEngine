# Example games

The `examples` folder of the repository has complete projects. Run them from the root of a source checkout, or play four of them [in the browser](/).

## Pinfall

Marbles fall through a board of pegs. Box2D moves them and SQLite counts the points.

```sh
rook run examples/physics --offline --frozen --trust-plugins
```

It needs a compiler, because it uses [plugins](/guide/plugins). [Read the source](https://github.com/Fanorisky/CastrelEngine/tree/main/examples/physics).

## Small samples

Looking for one feature instead of a whole game? The [samples](/samples/) are short, and each page shows the running program with its complete source.
