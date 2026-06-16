# Networking

A game can load data from a server, send a score, or keep a connection open for live events. The requests run next to the game loop, so the game never stops to wait.

On Android, add the permission to [`rook.json`](/guide/manifest#android).

```json
"platforms": { "android": { "permissions": ["INTERNET"] } }
```

## Load something

`http.get` returns a task. Start it, call `resume` once per step, and read `value` when it is done.

```rook
import bytes
import core
import game
import http

class News extends App {
    var request: [Task<core.Result<http.Response, String>>] = []
    var line: String = "SPACE TO LOAD"

    override fn update(dt: Float) {
        if pressed("space") && this.request.length == 0 {
            this.line = "LOADING"
            this.request = [http.get("https://example.com/news.txt")]
        }
        if this.request.length == 0 || this.request[0].resume() { return }
        match this.request[0].value() {
            Err(problem) => { print(problem); this.line = "NO CONNECTION" }
            Ok(reply) => {
                match bytes.decodeUtf8(reply.body) {
                    Ok(words) if reply.status == 200 => { this.line = words }
                    _ => { this.line = "SERVER SAYS ${reply.status}" }
                }
            }
        }
        this.request.clear()
    }

    override fn draw() {
        clear(0x171633)
        text(this.line, 20, 80, 0xffffff, 1)
    }

    override fn shutdown() { for task in this.request { task.cancel() } }
}

fn main() { run(News(), 320, 180, "News", 3) }
```

`Err` means that no answer arrived, for example without a connection. An answer such as 404 is an `Ok` with that `status`, so check both. Always give the player a way to go on without the network.

## Send a score

Describe the data as a `struct`, and `json` turns it into text and back. Wrong or missing fields become an `Err` and never reach your game.

```rook
import bytes
import core
import http
import json

struct Score { var name: String; var points: Int }
struct Board { var scores: [Score] }

fn submit(url: String, score: Score) -> core.Result<http.Request, String> {
    let fields = http.headers()
    fields.set("content-type", "application/json")
    let body = bytes.encodeUtf8(json.encode(score)?)?
    return Ok(http.Request("POST", url, fields, body))
}

test "scores survive the trip" {
    match submit("https://example.com/scores", Score("Rani", 420)) {
        Ok(request) => assert(request.method == "POST", "a request")
        Err(problem) => assert(false, problem)
    }
    match json.decode<Board>("{\"scores\":[{\"name\":\"Rani\",\"points\":420}]}") {
        Ok(board) => assert(board.scores[0].points == 420, "points")
        Err(problem) => assert(false, problem)
    }
}
```

Pass the request to `http.send` and handle the task as above.

::: warning
Players can change everything that their own computer sends. Let the server check a score, and never put a password or a secret key into the game.
:::

## Keep a connection open

A WebSocket carries messages in both directions. For rooms, players and smooth movement, use the [`netplay` package](/guide/multiplayer), which is built on it.

```rook
import core
import game
import websocket

class Chat extends App {
    var opening: [Task<core.Result<websocket.Connection, String>>] = []
    var line: [websocket.Connection] = []
    var reading: [Task<core.Result<websocket.Message, String>>] = []
    var last: String = "CONNECTING"

    override fn init() { this.opening = [websocket.connect("wss://example.com/chat")] }

    override fn update(dt: Float) {
        if this.opening.length > 0 && !this.opening[0].resume() {
            match this.opening[0].value() {
                Ok(connection) => { this.line = [connection]; this.last = "READY" }
                Err(_) => { this.last = "NO CONNECTION" }
            }
            this.opening.clear()
        }
        if this.line.length == 0 { return }
        if this.reading.length == 0 { this.reading = [this.line[0].receive()] }
        if this.reading[0].resume() { return }
        match this.reading[0].value() {
            Ok(message) => {
                match message {
                    Text(words) => { this.last = words }
                    Binary(_) => {}
                    Closed(_, _) => { this.last = "CLOSED"; this.line.clear() }
                }
            }
            Err(_) => { this.last = "LOST"; this.line.clear() }
        }
        this.reading.clear()
    }

    override fn draw() {
        clear(0x171633)
        text(this.last, 20, 80, 0xffffff, 1)
    }
}

fn main() { run(Chat(), 320, 180, "Chat", 3) }
```

## What works where

| | Desktop | Android | Web |
| --- | --- | --- | --- |
| `http.get`, `http.send` | Yes | Yes | Yes, when the other site allows it |
| `websocket.connect` | Yes | Yes | Yes. Pages on `https://` can only open `wss://` |
| `tcp.connect`, `http.listen` and other servers | Yes | Yes | No |

HTTPS checks every certificate against the ones that the system trusts, on all platforms, and there is no switch to turn that off. A browser also asks the other server for permission. That server must answer with an `Access-Control-Allow-Origin` header that names your page.

## Test without a server

Keep the code that understands an answer apart from the code that fetches it, as `Score` and `Board` do above. A test then feeds it text. [Tests on a phone or in a browser](/guide/platforms#test-on-the-real-thing) can also call the real server.
