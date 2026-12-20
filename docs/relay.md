# Neon Relay

[Engine guide](game.md) · [Game source](../examples/relay/src) · [Perfect replay](../examples/relay/perfect.input)

<p align="center">
  <img src="media/relay.png" width="48%" alt="Neon Relay title screen">
  <img src="media/relay-play.png" width="48%" alt="The courier lining up with a gold cell in the left lane">
</p>

Collect 12 gold cells while avoiding red barriers. Each collision costs one of the ship's three energy points. A missed cell or a collision ends the current combo. The selected lane changes as soon as a key press arrives. The ship's position on screen eases toward that lane over the next few frames.

## Play

Run `rook run examples/relay` from the repository root with Castrel's `rook` on your path.

| Key | Action |
| --- | --- |
| Space or Enter | Start |
| Left or A | Move one lane left |
| Right or D | Move one lane right |
| P | Pause or resume |
| R | Restart |
| Esc | Exit |

## Follow one beat

1. [course.rook](../examples/relay/src/course.rook) computes the beat length at compile time. At 90 beats per minute and 60 simulation frames per second, `Beat` is 40 frames. A marker travels for three beats, or 120 frames.
2. The `Course` constructor registers the `stream` coroutine with a [scheduler](../lib/game/tasks.rook). It places one marker on the track per beat. Pausing the scene skips updates, keeping the chart and moving objects in sync.
3. When a marker reaches the pilot, `Course.update` checks the selected lane and emits a `Contact` through a [typed signal](../lib/game/events.rook). A cell can produce `Collect(index)` or `Miss`. A barrier produces `Impact` or `Dodge`.
4. [main.rook](../examples/relay/src/main.rook) connects the ship's `respond` method and a separate flash effect to the same signal. The ship updates its energy, score, and combo. The effect reacts only to a collected cell.
5. [art.rook](../examples/relay/src/art.rook) draws the track and ship. A marker's scale increases with age. Its screen position combines a fixed vanishing point with an offset for the lane and travel distance.

To change the rhythm, edit the argument to `beatFrames` and restart the game. The supplied replay uses absolute frame numbers, so timing changes can alter its result.

## Verify a run

```sh
rook test examples/relay
rook run examples/relay --headless --frames 820 \
  --input examples/relay/perfect.input --screenshot relay.png
```

The tests cover timing, collision events, and player state. The replay prints the final score.

```text
Neon Relay clear: 12/12 CELLS    BEST COMBO 12
```

For an intermediate frame, change `--frames 820` to `--frames 155`. To check the native build against the VM, run the following commands after the full replay.

```sh
rook bundle examples/relay -o dist/relay
dist/relay/relay --headless --frames 820 \
  --input examples/relay/perfect.input --screenshot native.png
cmp relay.png native.png
```

A successful comparison prints nothing. The [integration suite](../tests/integration.py) also checks bytecode execution, a failed run, and pause timing.
