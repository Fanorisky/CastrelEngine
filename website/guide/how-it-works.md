# How Castrel works

You can make games without reading this page. It helps when you want to know what happens after `rook run`, or why something is fast or slow.

## From source to screen

```text
main.rook ──> compiler ──> bytecode ──> CastleVM ──> your update() and draw()
                 │                         │
                 │                         ├─ x86-64, ARM64: machine code, made while the game runs
                 │                         ├─ browser: WebAssembly, made when the page opens
                 │                         └─ others, --debug, --profile: interpreter
                 │
                 └──> C11 ──> your C compiler ──> executable (rook bundle, --native)

shader.rksl ──> compiler ──> GLSL for OpenGL, OpenGL ES and WebGL
```

- **[Rook](https://fanorisky.github.io/RookLang/)** is the language. Its compiler checks all types and writes bytecode, a compact file that is the same for every platform.
- **[CastleVM](https://github.com/Fanorisky/CastleVM)** runs the bytecode. It verifies a file before running it, cleans up memory, and turns each function into machine code when it is first called.
- **Castrel** is the engine around it, written in C++ and Rook. It has the window, graphics, sound, input and files, and the modules `game` and `three` that you import.

This is why one build of a game runs everywhere. An Android package holds the same bytecode as your desktop run, next to a ready engine for each processor type. No C compiler is involved, and the build takes seconds.

## One turn of the loop

1. The engine collects input from the system.
2. `update(dt)` runs as many times as fixed steps have passed, usually once. Each step sees the same `dt`.
3. `draw()` runs once and records what to draw.
4. The renderer joins neighbors that share an image into one draw call and hands them to the graphics card.
5. The engine waits for the display.

Fixed steps are the reason that a [replay](/guide/testing#replays) gives the same result on every computer, and that a slow phone runs the same game with fewer pictures instead of a slower one. [The game loop](/guide/game-loop) has the details.

## Which code runs where

| Work | Done by |
| --- | --- |
| Your rules, scenes and interface | Your Rook code, as machine code |
| Particles, sprite batches, text layout | The engine, in C++ |
| Tile layers, effects, [kernels](/guide/shaders-kernels) | The graphics card |
| Decoding images, sounds, fonts and models | Worker threads |

Rook code calls the engine through typed functions. A call costs little, but thousands per frame add up, which is why [batches](/guide/sprites#thousands-of-sprites) exist.

## Hot reload

`rook run --watch` compiles a changed file and compares it with the running program. When only the insides of functions differ, the VM swaps them between two frames. Objects, arrays and the window stay where they are. A new field or class would change the shape of existing objects, so that asks for a restart.

On a phone the same happens over USB: the tool sends the new bytecode and changed assets to the app.

## Shaders

[RKSL](/guide/shaders) is compiled by the engine itself, not by the graphics driver. It finds wrong types before the game starts, joins shaders that belong together and writes GLSL for the driver at hand. `rkslc test` even runs a shader on the CPU, so that a build server without a graphics card can check it.

## Without a graphics card

The software renderer draws 2D and simple 3D on the CPU, with the same result on every computer. Tests and replays use it when there is no display.

## Memory

Objects are freed by themselves when nothing refers to them. The cleaner works in short pauses, and [creating fewer objects per frame](/guide/performance#less-work-in-update) keeps them short. Images, sounds and meshes are held by the engine. Closing the game frees them, and [assets](/guide/assets) explains how to release them earlier.

## Safety

Bytecode is checked before it runs, and every index into an array is checked while it runs, also in native builds. A mistake stops the game with a file name and line instead of damaging memory. [Plugins](/guide/plugins) are C code outside of these checks, so Rook asks for `--trust-plugins` first.
