# Multiplayer

The `netplay` package connects players in rooms. One server decides what happens. It sends snapshots of the game, and each client blends between them, so movement stays smooth on an uneven connection. The same Rook code can run on the server and in the game.

```sh
rook new arena --game
cd arena
rook add registry:netplay@1.0.0
```

## The rules

Put everything that server and client must agree on into one file. It draws nothing.

```rook ignore
// src/rules.rk
namespace rules

struct Steer { var x: Float; var y: Float }

const SPEED = 90

class Player {
    var id: Int
    var x: Float = 160
    var y: Float = 90
    var goX: Float = 0
    var goY: Float = 0

    fn step(dt: Float) {
        this.x = clamp(this.x + clamp(this.goX, -1, 1) * SPEED * dt, 8, 312)
        this.y = clamp(this.y + clamp(this.goY, -1, 1) * SPEED * dt, 8, 172)
    }
}
```

The client sends where it wants to go, not where it is. A changed client can then not jump across the map.

## The server

Extend `Room`. The server creates one for each room name that players ask for.

```rook ignore
// src/server.rk
import json
import netplay
import rules

class Arena extends netplay.Room {
    var players: [rules.Player] = []

    override fn joined(member: netplay.Member) { this.players.push(rules.Player(member.id)) }

    override fn left(member: netplay.Member) {
        for i in 0..this.players.length {
            if this.players[i].id == member.id { this.players.remove(i); return }
        }
    }

    override fn received(member: netplay.Member, kind: String, data: json.Value) {
        match json.fromValue<rules.Steer>(data) {
            Err(_) => member.kick("invalid steering")
            Ok(steer) => {
                for player in this.players {
                    if player.id == member.id { player.goX = steer.x; player.goY = steer.y }
                }
            }
        }
    }

    override fn step(dt: Float) { for player in this.players { player.step(dt) } }

    override fn states() -> [netplay.State] {
        let result: [netplay.State] = []
        for player in this.players { result.push(netplay.State(player.id, [player.x, player.y])) }
        return result
    }
}

async fn main() {
    let server = netplay.Server(fn(name: String) -> netplay.Room { return Arena() })
    match server.listen("0.0.0.0", 7777) {
        Ok(port) => print("ready on port ${port}")
        Err(problem) => assert(false, problem)
    }
    await server.run()
}
```

| Method of `Room` | When it runs |
| --- | --- |
| `joined(member)`, `left(member)` | A player arrived or left |
| `received(member, kind, data)` | A message arrived. Check it before you use it |
| `step(dt)` | Many times per second. Move everything here |
| `states()` | After each step. Return what clients should see |

`broadcast(kind, data)` reaches everyone in the room and `member.send(kind, data)` one player. Use them for things that happen once, such as a hit or the end of a round.

## The game

`update` never waits, so it fits into the game loop.

```rook ignore
// src/main.rk
import game
import netplay
import rules

class Arena extends App {
    var client: netplay.Client = netplay.Client()
    var wait: Float = 0
    var note: String = "CONNECTING"

    override fn init() { this.client.connect("ws://127.0.0.1:7777", "lobby", "Rani") }

    fn read() {
        while true {
            match this.client.poll() {
                None => { return }
                Some(event) => {
                    match event {
                        Open(id) => { this.note = "PLAYER ${id}" }
                        Closed(reason) => { this.note = "OFFLINE"; print(reason) }
                        _ => {}
                    }
                }
            }
        }
    }

    override fn update(dt: Float) {
        this.client.update()
        this.read()
        this.wait -= dt
        if this.wait > 0 { return }
        this.wait = 0.05
        var x = 0.0
        var y = 0.0
        if down("left") { x -= 1 }
        if down("right") { x += 1 }
        if down("up") { y -= 1 }
        if down("down") { y += 1 }
        this.client.send("steer", rules.Steer(x, y))
    }

    override fn draw() {
        clear(0x171633)
        for state in this.client.states() {
            var color = 0x8d6bff
            if state.id == this.client.id { color = 0xffc766 }
            circle(state.values[0], state.values[1], 8, color)
        }
        text(this.note, 8, 8, 0xffffff, 1)
    }

    override fn shutdown() { this.client.close() }
}

fn main() { run(Arena(), 320, 180, "Arena", 3) }
```

## Try it

Start the server in one terminal, and the game in two others.

```sh
rook run src/server.rk
rook run
```

For a phone in the same network, use the address of your computer instead of `127.0.0.1`, and add the `INTERNET` permission.

## Make it feel quick

- `states()` shows the game a moment in the past, which is what makes it smooth. Raise `client.delay` when movement stutters.
- Move your own player at once with the same rules, and correct it with `client.latest()` when it is far from the server's position.
- Send input about 20 times per second, not in every frame.
- `client.latency` is the time to the server and back in milliseconds. Show it to players.

## Send only what changed

`states()` is for positions. Scores, inventories and other data change rarely, and most of it stays the same. The `sync` package compares a struct with what it sent before:

```sh
rook add registry:sync@1.0.0
```

```rook ignore
@derive(sync.Synced)
struct Status { var left: Int = 1; var lit: [Int] = []; var scores: [(Int, Int)] = [] }

// In the room. A new player gets everything once.
var status: sync.Sender<Status> = sync.Sender<Status>()

override fn joined(member: netplay.Member) {
    match this.status.full() { Some(whole) => member.send("status", whole), None => {} }
}
fn report(status: Status) {
    match this.status.changes(status) { Some(news) => this.broadcast("status", news), None => {} }
}

// In the game.
var news: sync.Receiver<Status> = sync.Receiver<Status>(Status())

Message(kind, data) => {
    match this.news.apply(core.expect(json.fromValue<String>(data))) {
        Ok(status) => { this.status = status }
        Err(problem) => print(problem)
    }
}
```

Fields can be numbers, texts, arrays, maps, tuples, `Option`, enums and other structs, and only the outer one needs the annotation. These messages take fewer bytes than JSON. A broken message changes nothing and returns an error.

Messages build on each other, so send them over a connection that keeps their order, as `netplay` does. Set `decimals` of a sender when numbers may be rounded.

## Put the server online

A server is an ordinary Rook program without graphics. `rook build src/server.rk --native` makes an executable for your Linux host. Pages on `https://` can only open `wss://` addresses, so use `listenTLS` with a certificate or put a proxy with TLS in front. Set `origins` of the server to the address of your page, and keep its limits `maxRooms`, `maxMembers` and `maxMessages`.

The [package page](https://github.com/Fanorisky/rook-netplay) lists every member.
