# Moving characters

`play` and a short fade are enough for many games. [Animated models](/guide/models#animated-models) shows them. This page mixes clips, reacts to steps, and moves faces, heads and hair.

<LiveSample id="moving-character" />

## From standing to running

A `Blend` puts clips on a line or a map. The closest ones mix, and they stay in step: a slow walk and a run put down the same foot at the same time.

```rook
import game
import three.animation as animation
import three.mesh as mesh
import three.scene as scene

class Walk extends App {
    var world: scene.World = scene.World()
    var speed: animation.Blend = animation.Blend().add("idle", 0).add("walk", 1.5).add("run", 5)
    var hero: [animation.Player] = []

    override fn init() {
        let rig = animation.Rig(mesh.load("hero.glb").mesh)
        this.world.addChild(rig.node())
        this.hero = [animation.Player(rig)]
        this.hero[0].playBlend(this.speed)
    }

    override fn update(dt: Float) {
        var goal = 0.0
        if down("space") { goal = 5 }
        this.speed.x += (goal - this.speed.x) * min(1, dt * 6)
        this.hero[0].update(dt)
    }

    override fn draw() {
        clear(0)
        this.world.draw()
    }
}

fn main() { run(Walk(), 640, 360, "Walk", 2) }
```

With a second number, clips lie on a map: `add("left", -1, 0)`, `add("right", 1, 0)`, `add("forward", 0, 1)`. Then set `x` and `y` of the blend.

## Arms do something else

`playOver(clip, bone)` plays a clip only for a bone and what hangs on it, while the rest goes on. It fades in and out, and ends with its clip unless it repeats.

```rook
import game
import three.animation as animation
import three.mesh as mesh

fn main() {
    window(64, 64, "Attack", 1)
    let player = animation.Player(animation.Rig(mesh.load("hero.glb").mesh))
    player.play("run")
    player.playOver("slash", "chest")
    player.update(0.1)
    print(player.playsOver())
}
```

## React to a moment

`mark` names a time of a clip. `reached` sends that name whenever the clip passes it, also when it repeats, runs faster, or a frame was long.

```rook
import game
import three.animation as animation
import three.mesh as mesh

fn main() {
    window(64, 64, "Steps", 1)
    let player = animation.Player(animation.Rig(mesh.load("hero.glb").mesh))
    player.mark("walk", 0.1, "left foot")
    player.mark("walk", 0.4, "right foot")
    player.reached.connect(fn(name: String) { print(name) })
    player.play("walk")
    for frame in 0..60 { player.update(1 / 60.0) }
}
```

## Look at something

`turnBone` turns a bone further than its clip does. The angles are in radians and stay until you change them.

```rook
import game
import three
import three.animation as animation
import three.mesh as mesh

fn main() {
    window(64, 64, "Look", 1)
    let rig = animation.Rig(mesh.load("hero.glb").mesh)
    rig.setPose("idle", 0)
    rig.turnBone(rig.find("head"), Vec3(0, 0.6, 0))
}
```

## Hair, tails and capes

A `Swing` moves a bone and the first bone below each of them like a spring. Call its `update` after the player.

```rook
import game
import three.animation as animation
import three.mesh as mesh
import three.scene as scene

class Cape extends App {
    var world: scene.World = scene.World()
    var hero: [animation.Player] = []
    var node: scene.Node3D = scene.Node3D()
    var arm: [animation.Swing] = []

    override fn init() {
        let rig = animation.Rig(mesh.load("hero.glb").mesh)
        this.node = this.world.addChild(rig.node())
        this.hero = [animation.Player(rig)]
        this.hero[0].play("run")
        let swing = animation.Swing(rig, "arm.L")
        swing.stiffness = 60
        swing.gravity = 8
        // Stay outside of the body.
        swing.avoid("chest", 0.2)
        this.arm = [swing]
    }

    override fn update(dt: Float) {
        this.hero[0].update(dt)
        this.arm[0].update(dt, this.node)
    }

    override fn draw() {
        clear(0)
        this.world.draw()
    }
}

fn main() { run(Cape(), 640, 360, "Cape", 2) }
```

| Field | Effect |
| --- | --- |
| `stiffness` | How strongly the bones return to the clip. Starts at 120 |
| `damping` | How fast they calm down. Starts at 6 |
| `gravity` | Pulls down, in units per second squared. Starts at 0 |

## Faces

Shape keys, which glTF calls morph targets, bend a mesh into another form such as a smile. Clips can move them, and so can the game.

```rook ignore
for name in rig.shapes() { print(name) }
rig.setShape("smile", 0.8)
```

A shape that the game has set no longer follows the clips. The vertices only move again when an amount changes.

## Clips from another file

`learn` lends a rig the clips of another model. The bones need the same names, but they can have other lengths, so a child can walk like an adult.

```rook ignore
let moves = mesh.load("moves.glb").mesh
let rig = animation.Rig(mesh.load("child.glb").mesh)
rig.learn(moves)
rig.setPose("dance", 0.5)
```

## All layers yourself

`setClips` mixes any number of clips without a player. Clips for the whole body share it by weight. With a node, a clip lies on top of the others.

```rook
import game
import three.animation as animation
import three.mesh as mesh

fn main() {
    window(64, 64, "Layers", 1)
    let rig = animation.Rig(mesh.load("hero.glb").mesh)
    rig.setClips([animation.ClipAt("walk", 0.2, 3), animation.ClipAt("run", 0.2, 1),
                  animation.ClipAt("slash", 0.1, 0.5, rig.find("chest"))])
}
```
