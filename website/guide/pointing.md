# Hover, click and drag

`game.pointing` tells objects of the scene graph what the mouse or a finger does with them. Each can have a shape of its own.

<LiveSample id="tangram" />

## Watch an object

Make one `Pointer2D` for the node that holds everything, and `watch()` each object with a path. The path uses the coordinates of the object, so it moves, turns and grows with it.

```rook
import game
import game.graphics as gfx
import game.pointing as pointing

class Coin extends Node2D {
    var color: Int = 0xffc857
    override fn draw() { gfx.disk(0, 0, 24, gfx.Color(this.color)) }
}

class Table extends App {
    var root: Node2D = Node2D()
    var pointer: pointing.Pointer2D = pointing.Pointer2D(Node2D())

    override fn init() {
        this.pointer.root = this.root
        for i in 0..3 {
            let coin = Coin()
            coin.position = Vec2(80 + i * 80, 90)
            this.root.addChild(coin)
            let target = this.pointer.watch(coin, gfx.Path().ellipse(0, 0, 24, 24))
            target.draggable = true
            target.entered.connect(fn(at: Vec2) { coin.color = 0xffe3a3 })
            target.left.connect(fn(at: Vec2) { coin.color = 0xffc857 })
            target.clicked.connect(fn(at: Vec2) { print("coin ${i + 1}") })
        }
    }

    override fn update(dt: Float) { this.pointer.update() }
    override fn draw() { clear(0x1d3b2f); this.root.drawTree() }
}

fn main() { run(Table(), 320, 180, "Table", 3) }
```

Where objects overlap, only the one in front reacts. Hidden objects never do.

| Signal of a target | Sent when |
| --- | --- |
| `entered`, `left` | The pointer comes over the object or leaves it |
| `clicked` | The button or finger went down and up on the object |
| `dragStarted` | The pointer moved more than 4 pixels while held |
| `dragMoved` | It moved again during a drag |
| `dropped` | The drag ended |

All of them carry the place of the pointer. `hovered`, `held` and `dragging` say the same at any time.

With `draggable`, the object follows the pointer. Leave it off to do something else during a drag, such as drawing a line. Set `enabled` to `false` to ignore an object for a while, and call `forget(node)` when it leaves the game. This clears `hovered`, `held` and `dragging` immediately. Forgetting a node during a drag cancels it without a click or drop.

## With a camera or an interface

`updateAt(place, free)` takes the place in the world. Pass `false` for `free` while a button of the interface is under the pointer.

```text
this.root.update()
let menu = Box(this.menu.x, this.menu.y, this.menu.width, this.menu.height)
let free = !menu.contains(mouseX(), mouseY())
this.pointer.updateAt(this.camera.screenToWorld(Vec2(mouseX(), mouseY())), free)
```

For objects in 3D, see [Rays and picking](/guide/3d-picking).
