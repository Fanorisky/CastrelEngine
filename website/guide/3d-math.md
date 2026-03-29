# 3D math

Most games need only `Vec3` and a few helpers. Quaternions and matrices are there for smooth rotation and custom transforms.

## Vec3

```rook
import three

fn main() {
    let a = Vec3(1, 2, 2)
    let b = Vec3(0, 0, 4)
    print(a.length())
    print((a + b).z)
    print((b - a).unit().length())
    print(a.dot(b))
    print(a.cross(b).x)
}
```

| Operation | Use |
| --- | --- |
| `a + b`, `a - b`, `a * 2` | Move, find a difference, scale |
| `length()` | Length. The distance is `(b - a).length()` |
| `unit()` | The same direction with length 1 |
| `dot(b)` | Positive when both point the same way. For unit vectors it is the cosine of the angle |
| `cross(b)` | A direction at right angles to both |

## Face a target

`atan2` gives the angle on the ground. Models should look along positive Z.

```rook
import three

fn facing(from: Vec3, to: Vec3) -> Float {
    return atan2(to.x - from.x, to.z - from.z)
}

fn canSee(eye: Vec3, forward: Vec3, target: Vec3) -> Bool {
    return forward.unit().dot((target - eye).unit()) > 0.7
}

test "guards look at the player" {
    assert(abs(facing(Vec3(), Vec3(5, 0, 0)) - 1.570796) < 0.001, "to the right")
    assert(canSee(Vec3(), Vec3(0, 0, 1), Vec3(1, 0, 5)), "in front")
    assert(!canSee(Vec3(), Vec3(0, 0, 1), Vec3(0, 0, -5)), "behind")
}
```

Assign the result to `node.rotation.y`.

## Quaternions

Turning between two sets of angles can take a strange path. A `Quaternion` stores a rotation in a form that blends cleanly.

```rook
import three
import three.math as math

fn main() {
    let start = math.quaternionEuler(Vec3(0, 0, 0))
    let end = math.quaternionAxis(Vec3(0, 1, 0), 3.14159 / 2)
    let half = math.quaternionSlerp(start, end, 0.5)
    let ahead = half.rotate(Vec3(0, 0, 1))
    assert(abs(ahead.x - ahead.z) < 0.001, "45 degrees")
}
```

| Function or method | Result |
| --- | --- |
| `quaternionAxis(axis, angle)` | A turn around an axis |
| `quaternionEuler(rotation)` | The same rotation as `Node3D.rotation` |
| `quaternionSlerp(a, b, amount)` | A rotation between two others |
| `a.multiply(b)` | Apply `b`, then `a` |
| `rotate(point)` | Turn a point |

Nodes store angles, not quaternions. Use quaternions for your own calculations, such as aiming or camera paths.

## Matrices

`node.globalTransform()` returns the complete transform of a node as a `Matrix4`. `point` applies it to a position, `vector` to a direction, and `inverse` reverses it. `math.compose(position, quaternion, scale)` builds one. The shortcuts `node.toWorld` and `node.toLocal` cover [most cases](/guide/3d-nodes#convert-positions).

For angles, easing and random numbers, see [math and random](/guide/math).
