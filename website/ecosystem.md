# The Castrel ecosystem

Castrel combines a game SDK, a language toolchain and a bytecode runtime.

## Castrel Engine

The game layer provides rendering, input, audio, assets, UI and scene APIs. Its platform runtime is shared by source, bytecode and native execution.

[Engine guide](/reference/engine-guide) · [Repository](https://github.com/Fanorisky/CastrelEngine)

## Rook

Rook provides static typing, a compiler, CLI, language server and Git-based package management. Use `rook build --native` for native compilation.

[Language guide](https://github.com/Fanorisky/RookLang/blob/main/docs/language.md) · [Toolchain guide](https://github.com/Fanorisky/RookLang/blob/main/docs/toolchain.md)

## CastleVM

CastleVM verifies and executes RBC bytecode. It also provides the managed runtime and embedding interfaces used by native programs.

[Runtime reference](https://github.com/Fanorisky/CastleVM/blob/main/docs/runtime.md) · [Repository](https://github.com/Fanorisky/CastleVM)

## Development workflow

1. Create a project with `rook new demo --game`.
2. Iterate with `rook run demo --watch`.
3. Run tests with `rook test demo`.
4. Package a native game with `rook bundle demo -o dist/demo`.

[Get started](/guide/quick-start)
