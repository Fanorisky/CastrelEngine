# Signals

A signal lets one part of a game announce something without knowing who listens. A coin does not need to know about the score, the sound and the door that react to it.

<LiveSample id="signals" />

## Send and receive

The type in `Signal<T>` is what each message carries.

```rook
import game.events as events

class Player {
    var health: Int = 3
    var hurt: events.Signal<Int> = events.Signal<Int>()

    fn hit(amount: Int) {
        this.health -= amount
        this.hurt.emit(this.health)
    }
}

fn main() {
    let player = Player()
    player.hurt.connect(fn(left: Int) { print("health ${left}") })
    player.hurt.once(fn(left: Int) { print("first hit") })
    player.hit(1)
    player.hit(1)
}
```

This prints `health 2`, `first hit` and `health 1`. Listeners run at once, in the order they were connected. `emit` returns when all of them are done.

To send several values, use a class or an [enum](/guide/language#choices-with-enums) as the type.

## Stop listening

`connect` and `once` return a number. Pass it to `disconnect`. When an object has many connections, use `subscribe` with an owner name and drop them all together.

```rook
import game.events as events

fn main() {
    let beat = events.Signal<Int>()
    var count = 0
    let id = beat.connect(fn(n: Int) { count += 1 })
    beat.emit(0)
    beat.disconnect(id)
    beat.emit(1)

    beat.subscribe("level", "effects", fn(n: Int) { count += 10 })
    beat.pauseGroup("effects", true)
    beat.emit(2)
    beat.pauseGroup("effects", false)
    beat.emit(3)
    beat.disconnectOwner("level")
    beat.emit(4)
    assert(count == 11, "one beat, then ten")
}
```

| Method | Effect |
| --- | --- |
| `connect(f)` | Call `f` for every message |
| `once(f)` | Call `f` for the next message only |
| `subscribe(owner, group, f)` | Connect with names for later control |
| `emit(value)` | Send a message |
| `disconnect(id)` | Remove one listener. Returns `false` if it was already gone |
| `disconnectOwner(owner)` | Remove all listeners of an owner |
| `pauseGroup(group, paused)` | Mute or unmute a group |
| `clear()` | Remove every listener |

## While a signal is running

A listener may connect or disconnect others. A removed listener is skipped at once. A new one waits for the next message.

A signal keeps its listeners alive. If a short-lived object listens to a long-lived signal, disconnect it when it goes away.

Buttons and other [controls](/guide/ui-controls), [tweens](/guide/tweens) and [state machines](/guide/state#state-machines) all report through signals.
