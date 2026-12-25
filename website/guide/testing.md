# Tests and replays

Castrel can check game rules with small tests and play a whole game from a file of recorded input. Neither needs a screen, so both work on a build server.

## Tests

A `test` block sits next to your code and is ignored when the game runs.

```rook
import game

class Hero {
    var health: Int = 3
    fn hurt(amount: Int) { this.health = int(max(0, this.health - amount)) }
}

test "health never drops below zero" {
    let hero = Hero()
    hero.hurt(5)
    assert(hero.health == 0, "clamped")
}

test "a hit costs health" {
    let hero = Hero()
    hero.hurt(1)
    assert(hero.health == 2, "one lost")
}
```

```sh
rook test demo
rook test demo --filter health
```

A failed test names the line and the message.

```text
FAIL src/main.rook:8 health never drops below zero
runtime error: assertion failed: clamped
  at $file0::$test0 (src/main.rook:11:5)
```

Keep rules in classes that do not draw, as `Hero` does here. They are then easy to test. Each test starts fresh and stops after 10 million instructions, which `--limit` can change.

A test that needs images, meshes, saved data or other engine functions must open a window first. No real window appears. `sprites.png` is one of the [example files](/guide/assets#files-for-the-examples).

```rook
import game

test "the hero sheet loads and draws" {
    window(64, 64, "Test", 1)
    let hero = Sprite(texture("sprites.png"), 24, 24)
    hero.animate(0, 4, 10)
    hero.update(0.25)
    hero.draw()
}
```

## Run without a window

```sh
rook run demo --headless --frames 120 --screenshot shot.png
```

`--headless` turns off the window, sound and waiting between frames, so a minute of play takes seconds. Without `--frames`, it stops after one frame. The screenshot shows the last frame at canvas size.

Add `--target android` or `--target web` to run the tests [on a phone or in a browser](/guide/platforms#test-on-the-real-thing).

## Replays

A replay is a text file with the input for each frame. Each line starts with a frame number and lists **everything** held from then on. A number alone means nothing is held.

```text
# Run to the right and jump once.
0 right
25 right space
26 right
70
```

```sh
rook run demo --headless --frames 80 --input jump.input --screenshot jump.png
```

The same file always gives the same result, as long as your random numbers come from a [seeded stream](/guide/math) and not from the clock. Replays can therefore guard a whole level. Print a line when the level is complete and check for it.

```sh
rook run examples/moonkeep --headless --frames 550 \
  --input examples/moonkeep/perfect.input | grep "cleared: 9/9"
```

## Touch and other input

| Entry | Meaning |
| --- | --- |
| `right`, `space`, `mouse1` | A held key or mouse button |
| `mouse=120,80` | Pointer position on the canvas |
| `touch0=40,140` to `touch9=...` | Fingers. A finger missing from the next line is lifted |
| `tilt=0.2,1,0` | The [pull on the device](/guide/touch#tilt-and-shake) in x, y and z. It stays until the next entry |
| `message=ads:reward` | A message from an [Android bridge](/guide/android#java-and-kotlin), with `%XX` for special characters |
| `wheelup`, `wheeldown` | One step of the wheel |
| `pad0_a`, `pad0_leftx=0.8` | Buttons and sticks of a gamepad |
| `text=Hi%20there` | Typed text, with `%XX` for special characters |
| `resize=800,600` | A new window size |
| `focus=lost`, `focus=gained` | Leaving and returning to the window |

Replayed touches do not move the mouse. If your game reads the mouse, list both.

## In GitHub Actions

After installing the SDK, tests are ordinary commands.

```text
- run: rook check .
- run: rook test .
- run: rook run . --headless --frames 600 --input tests/level1.input
```

A failed test or a runtime error ends with an exit code other than 0, which marks the job as failed.
