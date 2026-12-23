# Native plugins in Castrel

[Castrel guide](game.md) · [Rook package format](https://github.com/Fanorisky/RookLang/blob/main/docs/plugins.md) · [C ABI](https://github.com/Fanorisky/CastleVM/blob/plugin-sdk-v1.0.0/docs/plugins.md)

## Play Pinfall

Drop ten marbles into a board of pegs. Tap the board to aim and drop, or move the chute with the arrow keys and press Space. Press R to reset. After ten landings, the next drop starts another round. The SQLite database lives in memory for this game session.

Use the Castrel build of `rook`. The SDK includes the three locked Git bundles, the local frame adapter and matching headers. Review native sources before granting the process permission to build and load plugins. The first run needs a local C17 and C++20 toolchain, CMake and Ninja.

```sh
rook check examples/physics --offline --frozen
rook run examples/physics --offline --frozen --trust-plugins
rook bundle examples/physics --offline --frozen --trust-plugins -o dist/physics
dist/physics/physics --headless --frames 620 --renderer software \
  --input examples/physics/touch.input --screenshot pinfall.png
```

The replay produces 100, 125 and 225 points. [The regression test](../tests/physics.py) compares the VM and C11 score logs and PNG files from a cold offline install.

- [The game](../examples/physics/src/main.rook) advances a Box2D world from the fixed update callback. Static peg and wall bodies own their shapes. Each marble has one dynamic body. The game destroys a marble when it reaches a bin, then closes the world after its last body.
- Each landing inserts a bound integer inside a SQLite transaction. A second statement checks the running total and row count against the result from mathx. Statements are finalized before the connection closes.
- [The project manifest](../examples/physics/rook.json) imports the three public libraries at exact commits plus [castrel_frame](../extensions/frame/rook.json). The general physics library has no Castrel dependency.

## Frame capability v1

Install the public header as `<castrel/frame.h>`. The [canonical header](../extensions/frame/native/castrel/frame.h) and [small adapter](../extensions/frame/native/frame.c) are shipped together. A plugin discovers the capability by calling the host during a synchronous callback.

```c
const CastrelFrameV1* frame = host->capability(
    host->context, CASTREL_FRAME_CAPABILITY, CASTREL_FRAME_VERSION);
if (frame && frame->struct_size >= sizeof(*frame) && frame->version == 1) {
    double dt = frame->fixed_seconds;
    /* Advance a simulation once for the current fixed update. */
}
```

The table belongs to the game instance. Read it on the runtime thread and copy only the scalar values you need. Its pointer expires when the plugin call returns. The host returns null before a window opens, after the loop exits, for an unknown name or version, on a worker thread, or in a standalone VM. The Rook adapter offers `available()` for discovery. `fixedSeconds()` and `index()` fail explicitly when unavailable.

The zero-based index advances after presentation. Several updates can share it, and a paused frame can have no update. Use the configured fixed step for each update. No renderer pointers, persistent callbacks or SDL objects cross this interface. The frame capability is independently versioned from plugin ABI 1.0 and RBC 7.

## Deployment

Desktop VM runs load selected libraries by exact path. Native bundles link components and include the registration table. Android and Web always link the selected closure at build time. `tools/stage-game.sh` delegates resolution to `rook stage-plugins` before Gradle or Emscripten runs. Set `CASTREL_TRUST_PLUGINS=1` only for a reviewed graph. `CASTREL_ROOK_FROZEN=1` checks the lockfile and `CASTREL_ROOK_OFFLINE=1` forbids Rook package downloads. Provision the platform toolchains and their dependencies separately.

Follow the [Android](https://github.com/Fanorisky/CastrelEngine/tree/main/android) and [Web](https://github.com/Fanorisky/CastrelEngine/tree/main/web) guides for build and verification commands. A native build has host privileges. Keep the [license notices](../THIRD_PARTY_NOTICES.md) with redistributed artifacts.
