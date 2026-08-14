"""Check the 3D scene graph, materials, cameras and lighting on both renderers."""
import math
import os
from pathlib import Path
import tempfile

from PIL import Image
from render_api import compare, rook, run


LAMPS = """import bytes
import game
import game.math as math
import three
import three.effects as effects
import three.light as light
import three.mesh as mesh
import three.scene as scene

fn shade(world: scene.World, target: effects.RenderTarget) -> Bytes {
    target.begin()
    target.clear(0, 1)
    world.draw()
    target.end()
    return target.pixels()
}
fn dark() -> scene.World {
    let world = scene.World()
    world.sky.background = false
    world.sky.intensity = 0
    world.sky.ambient = 0
    world.sky.fog = 0
    world.camera.eye = Vec3(0, 9, -9)
    world.camera.target = Vec3(0, 0, 0)
    let floor = world.addChild(mesh.plane())
    floor.scale = Vec3(20, 1, 20)
    floor.material.roughness = 1
    let box = world.addChild(mesh.cube())
    box.position = Vec3(1, 0.6, 0.5)
    box.material.roughness = 0.3
    return world
}
fn add(world: scene.World, items: [Light3D], spots: [SpotLight3D], idle: Int) {
    world.clearLights()
    for i in 0..idle { world.addLight(light.Point(Vec3(0, 1, 0), 0xffffff, 0, 1)) }
    for item in items { world.addLight(item) }
    for item in spots { world.addSpotLight(item) }
}
fn check(a: Bytes, b: Bytes, name: String) {
    var worst = 0.0
    var bright = 0
    for i in 0..a.length {
        worst = max(worst, abs(bytes.get(a, i) - bytes.get(b, i)))
        if i % 4 == 0 && bytes.get(a, i) > 20 { bright += 1 }
    }
    assert(worst <= 2 && bright > 200, "${name}: ${worst} ${bright}")
}
fn main() {
    window(16, 16, "lamps", 1)
    let target = effects.RenderTarget(96, 96)
    let world = dark()
    // The place of a light in the list changes nothing.
    let lamp = light.Point(Vec3(2.5, 2, -0.5), 0xffaa66, 30, 7)
    lamp.castsShadow = true
    let cone = light.Spot(Vec3(-2, 3, 0), Vec3(0.4, -1, 0.1), 0x66aaff, 40, 8)
    cone.castsShadow = true
    for flat in [false, true] {
        if flat { world.camera.orthographicHeight = 8 }
        add(world, [lamp], [cone], 0)
        let first = shade(world, target)
        add(world, [lamp], [cone], 60)
        check(first, shade(world, target), "late lamps ${flat}")
        let source = math.RandomStream(5)
        let many: [Light3D] = []
        for i in 0..200 {
            many.push(light.Point(Vec3(source.nextFloat() * 16 - 8, source.nextFloat() * 2 + 0.2, source.nextFloat() * 16 - 8),
                                  source.nextInt(0xffffff), 1.5, source.nextFloat() * 2 + 0.5))
        }
        add(world, many, [], 0)
        let forward = shade(world, target)
        let turned: [Light3D] = []
        for i in 0..200 { turned.push(many[199 - i]) }
        add(world, turned, [], 9)
        check(forward, shade(world, target), "many lamps ${flat}")
    }
    // A camera among the lamps, with some behind it.
    world.camera.orthographicHeight = 0
    world.camera.eye = Vec3(0, 1, 0)
    world.camera.target = Vec3(3, 0, 1)
    add(world, [lamp], [cone], 0)
    let inside = shade(world, target)
    add(world, [lamp], [cone], 30)
    check(inside, shade(world, target), "inside")

    let room = scene.World()
    room.sky = world.sky
    room.camera.eye = Vec3(0, 10, -0.001)
    room.camera.target = Vec3()
    room.camera.orthographicHeight = 8
    let floor = room.addChild(mesh.plane())
    floor.scale = Vec3(8, 1, 8)
    floor.material.roughness = 1
    floor.material.color = 0xbababa
    let panel = AreaLight3D()
    panel.position = Vec3(-1, 1.5, 0)
    panel.direction = Vec3(0.5, -1, 0)
    panel.width = 3
    panel.height = 2
    panel.up = Vec3(1, 0, 0)
    panel.radius = 1000
    panel.power = 20
    room.addAreaLight(panel)
    let picture = shade(room, target)
    var line = ""
    for y in 0..12 { for x in 0..12 { line += "${bytes.get(picture, ((y * 8 + 4) * 96 + x * 8 + 4) * 4)} " } }
    print(line)
}
"""


def lamps():
    """Lights behave the same anywhere in the list, and a panel gives the light of many small ones."""
    Path("lamps.rook").write_text(LAMPS)
    lines = [float(v) for v in run(rook, "run", "lamps.rook", "--headless", "--renderer", "gl").stdout.split()]
    length = math.hypot(.5, 1)
    ahead, up = (.5 / length, -1 / length), (1 / length, .5 / length)
    albedo = (186 / 255) ** 2.2
    errors = []
    for row in range(12):
        for column in range(12):
            x, z = 4 - (column * 8 + 4.5) / 96 * 8, 4 - (row * 8 + 4.5) / 96 * 8
            total = 0
            for i in range(24):
                for j in range(24):
                    a, b = ((i + .5) / 24 - .5) * 2, ((j + .5) / 24 - .5) * 3
                    way = (x - (-1 + up[0] * a), -(1.5 + up[1] * a), z - b)
                    distance = math.sqrt(sum(v * v for v in way))
                    out = (way[0] * ahead[0] + way[1] * ahead[1]) / distance
                    if out > 0:
                        total += out * -way[1] / distance / distance ** 2 / 576
            light = total * 20 * albedo * .96 / math.pi
            found = (lines[row * 12 + column] / 255) ** 2.2
            found = found / (1 - .52 * found)
            errors.append((abs(found - light), found, light, x, z))
    worst = max(errors)
    assert max(e[2] for e in errors) > .5 and worst[0] < .08, worst


LEVEL = """import bytes
import game
import three
import three.decals as decals
import three.effects as effects
import three.level as level
import three.mesh as mesh
import three.ray as ray
import three.scene as scene

class Made { var places: String = "" }

fn open(height: Float) -> scene.World {
    let world = scene.World()
    world.sky.background = false
    world.camera.eye = Vec3(3, 10, -6)
    world.camera.target = Vec3()
    world.camera.orthographicHeight = height
    return world
}
fn look(world: scene.World, target: effects.RenderTarget) -> Bytes {
    target.begin()
    target.clear(0, 1)
    world.draw()
    target.end()
    return target.pixels()
}
fn check(a: Bytes, b: Bytes, name: String) {
    var wrong = 0
    var bright = 0
    for i in 0..a.length {
        if abs(bytes.get(a, i) - bytes.get(b, i)) > 3 { wrong += 1 }
        if i % 4 == 0 && bytes.get(a, i) > 20 { bright += 1 }
    }
    assert(wrong <= 40 && bright > 200, "${name}: ${wrong} ${bright}")
}
fn red(world: scene.World, target: effects.RenderTarget) -> Int {
    let pixels = look(world, target)
    var count = 0
    for i in 0..pixels.length / 4 {
        if bytes.get(pixels, i * 4) > 90 && bytes.get(pixels, i * 4 + 1) < 40 { count += 1 }
    }
    return count
}

fn main() {
    window(64, 64, "level", 1)
    let target = effects.RenderTarget(100, 100)

    // Decals cover what they should, and nothing finds them.
    let world = open(0)
    world.camera.eye = Vec3(0, 10, -0.001)
    world.camera.orthographicHeight = 10
    let table = world.addChild(scene.Node3D())
    let top = table.addChild(mesh.cube())
    top.scale = Vec3(4, 1, -4)
    top.material.unlit = true
    let spots = decals.Decals(0, 3)
    spots.material.color = 0xff0000
    spots.material.unlit = true
    let down = ray.Ray(Vec3(0.3, 9, 0.2), Vec3(0, -1, 0))
    let hit = down.cast(world.root)
    near(hit.distance, 8.5, "table")
    assert(spots.add(table, hit.point, hit.normal, 2, 1), "covers")
    let flat = red(world, target)
    assert(flat >= 190 && flat <= 210, "2 by 1 at 10 pixels: ${flat}")
    spots.add(table, Vec3(2, 0.5, 0), Vec3(0, 1, 0), 2, 2)
    let half = red(world, target) - flat
    assert(half >= 160 && half <= 210, "only half lies on the table: ${half}")
    assert(!spots.add(table, Vec3(9, 0.5, 0), Vec3(0, 1, 0), 2, 2), "nothing there")
    table.position = Vec3(0, 3, 0)
    near(down.cast(world.root).distance, 5.5, "not a decal")
    assert(abs(red(world, target) - flat - half) < 12, "moves along")
    for i in 0..5 { spots.add(table, Vec3(-1, 3.5, i * 0.01), Vec3(0, 1, 0), 0.5, 0.5, 0.7) }
    assert(spots.count() == 3 && red(world, target) < 45, "the oldest ones go")
    spots.clear()
    assert(red(world, target) == 0, "clear")

    // A joined level looks the same with less work.
    let town = open(14)
    let parts = scene.Node3D()
    let brick = Material3D()
    brick.color = 0xcc8855
    let stone = Material3D()
    stone.color = 0x8899aa
    for x in -4..5 {
        for z in -4..5 {
            let house = parts.addChild(mesh.cube())
            house.position = Vec3(x * 1.1, 0, z * 1.1)
            house.rotation = Vec3(0.1 * x, 0.3 * z, 0)
            house.scale = Vec3(0.8, 1 + 0.1 * x, 0.6)
            if x % 2 == 0 { house.material = brick } else { house.material = stone }
            if z == 2 { house.scale.x = -0.8 }
            if z == 3 { house.addChild(mesh.sphere(12, 8)).position = Vec3(0, 1, 0) }
        }
    }
    parts.rotation = Vec3(0, 0.2, 0)
    parts.position = Vec3(0.2, 0, 0.1)
    town.addChild(parts)
    let before = look(town, target)
    let joined = level.merge(parts)
    let cells = level.merge(parts, 4)
    parts.dispose()
    town.addChild(joined)
    assert(joined.childCount() == 11 && cells.childCount() > 11, "groups ${joined.childCount()}")
    check(before, look(town, target), "joined")
    joined.dispose()
    town.addChild(cells)
    check(before, look(town, target), "joined in cells")

    // A wall hides what is behind it.
    let street = open(0)
    street.camera.eye = Vec3(0, 1, -8)
    street.camera.target = Vec3(0, 1, 0)
    let wall = street.addChild(mesh.cube())
    wall.scale = Vec3(8, 8, 0.5)
    let yard = level.Hideable(Vec3(-1, 0, 3), Vec3(1, 2, 5))
    street.addChild(yard)
    let ball = yard.addChild(mesh.sphere(12, 8))
    ball.position = Vec3(0, 1, 4)
    for i in 0..6 { look(street, target) }
    assert(yard.hidden, "behind the wall")
    wall.position = Vec3(20, 0, 0)
    for i in 0..6 { look(street, target) }
    assert(!yard.hidden, "in sight")
    wall.position = Vec3()
    for i in 0..6 { look(street, target) }
    street.camera.eye = Vec3(0, 1, 2.9)
    look(street, target)
    assert(!yard.hidden, "the camera stands at the box")

    // Squares follow the camera.
    let log = Made()
    let land = level.Chunks(10, 1, fn(x: Int, z: Int) -> scene.Node3D {
        log.places += "${x},${z} "
        return mesh.plane()
    })
    assert(!land.follow(Vec3(5, 0, 5)) && land.has(0, 0) && land.count() == 1, "the nearest first")
    land.budget = 100
    assert(land.follow(Vec3(5, 0, 5)) && land.count() == 9, "all around")
    log.places = ""
    assert(land.follow(Vec3(15, 0, 5)) && land.count() == 12 && log.places == "2,-1 2,0 2,1 ", log.places)
    assert(land.follow(Vec3(-95, 0, 5)) && land.count() == 9 && land.childCount() == 9, "far away")
    near(land.childAt(0).position.x, -100, "corner")
}
fn near(a: Float, b: Float, where: String) { assert(abs(a - b) < 0.001, "${where}: ${a} ${b}") }
"""


def level():
    Path("level.rook").write_text(LEVEL)
    run(rook, "run", "level.rook", "--headless", "--renderer", "gl")


def world():
    folder = Path.cwd()
    Image.new("RGB", (4, 2), (30, 50, 70)).save(folder / "sky.png")
    cutout = Image.new("RGBA", (2, 1), (255, 255, 255, 255))
    cutout.putpixel((0, 0), (255, 255, 255, 0))
    cutout.save(folder / "cut.png")
    for renderer, image, stats in compare("world", folder):
        assert image.getpixel((0, 0)) == (30, 50, 70)
        # The orthographic camera preserves the same footprint at depths 2 and 12.
        assert image.crop((0, 0, 60, 60)).getcolors().count((900, (255, 0, 0))) == 1
        assert image.crop((120, 0, 180, 60)).getcolors().count((900, (0, 255, 0))) == 1
        for y in range(17, 43):
            red, green, blue = image.getpixel((90, y))
            assert abs(red - 128) <= 1 and green == 0 and abs(blue - 128) <= 1
        assert image.getpixel((24, 90)) == (0, 0, 255)  # discarded fragments leave depth intact
        assert image.getpixel((36, 90)) == (255, 255, 255)
        red, green, blue = image.getpixel((90, 90))
        assert red > 180 and green == blue == 0
        assert image.getpixel((150, 90))[1] > 200  # spotlight cone
        if renderer == "gl":
            assert stats["instances"] == 8 and stats["culled"] == 1
            assert stats["shadow_draws"] == 2

    for renderer, image, stats in compare("particles3d", folder):
        assert image.getpixel((2, 2)) == (0, 255, 0)
        assert image.getpixel((240, 10)) == (255, 0, 0)
        assert stats["instances"] == 6
        assert sum(1 for r, g, b in image.crop((113, 49, 142, 78)).getdata()
                   if g > 210 and b > 160) > 2
    # Rays, game-made meshes and lines. Both renderers agree on every pixel.
    pictures = [image for _, image, _ in compare("foundations", folder)]
    assert pictures[0].tobytes() == pictures[1].tobytes()
    for place, color in {(20, 20): (255, 0, 0), (60, 20): (0, 0, 0), (100, 20): (0, 255, 0),
                         (145, 10): (64, 64, 64), (160, 20): (0, 0, 255), (30, 80): (0, 0, 0),
                         (50, 80): (255, 255, 0), (80, 80): (0, 0, 0), (155, 95): (0, 255, 255),
                         (50, 140): (255, 0, 255), (105, 140): (32, 32, 32),
                         (120, 140): (255, 255, 255)}.items():
        assert pictures[0].getpixel(place) == color, (place, pictures[0].getpixel(place))

    for renderer, image, stats in compare("tone", folder):
        rows = [[image.getpixel((x, y)) for x in (20, 40, 60, 80, 110)] for y in (10, 27, 44)]
        def near(a, b, slack=3):
            return all(abs(m - n) <= slack for m, n in zip(a, b))
        # The glow of the last row reaches the others.
        assert near(rows[0][0], (255, 255, 255)) and near(rows[0][1], (64, 128, 192), 24), rows
        glow = image.getpixel((94, 44))
        far = [image.getpixel((x, 69))[0] for x in range(160)]
        if renderer == "software":
            assert rows[0] == rows[1] == rows[2] and glow == (32, 64, 96)
            continue
        assert all(near(a, b, 24) for a, b in zip(rows[0], rows[1])), rows
        assert not near(rows[1][1], rows[2][1], 24)  # another curve
        assert glow[0] > 80, glow
        assert max(far) - min(far) < 12 and 90 < far[0] < 160, far  # no flicker in the distance

    (folder / "tint.rksl").write_text(
        "shader Tint { fragment fn main(input: SurfaceInput) -> Surface {\n"
        "var s = input.surface\ns.color = Vec3(0, 1, 0)\nreturn s } }")
    # Bright red on the left and blue on the right, as runs and as single pixels.
    header = b"#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 2 +X 64\n"
    red, blue = bytes([200, 0, 0, 130]), bytes([0, 0, 200, 130])
    runs = bytes([2, 2, 0, 64]) + b"".join(
        bytes([160, a, 160, b]) for a, b in zip(red, blue))
    (folder / "room.hdr").write_bytes(header + runs + red * 32 + blue * 32)
    for renderer, image, stats in compare("glare", folder):
        def near(place, color, slack=4):
            found = image.getpixel(place)
            assert max(abs(a - b) for a, b in zip(found, color)) <= slack, (place, found, color)
        if renderer == "software":
            continue
        dark, sunny = (67, 67, 67), (167, 167, 167)
        near((180, 50), (255, 255, 255)), near((130, 50), dark), near((20, 20), dark)  # the wall
        near((50, 50), (153, 153, 153)), near((62, 50), dark)  # a spotlight and what blocks it
        for y in (150, 250):  # one map and three
            near((100, y), sunny), near((215, y), dark), near((285, y), sunny)
        near((48, 350), (226, 15, 15)), near((75, 350), (15, 15, 226))  # a mirror
        near((120, 350), (164, 15, 169), 8)  # all light together
        near((165, 350), (195, 13, 35), 10), near((195, 350), (39, 13, 195), 10)
        assert image.getpixel((240, 350))[1] >= image.getpixel((240, 350))[0]  # with a shader
        near((98, 350), (0, 255, 0))  # the outline
        red, green, _ = image.getpixel((80, 466))
        assert image.getpixel((161, 440))[0] < 145 and image.getpixel((230, 440))[0] > 155  # a corner
        assert red > green + 60 and image.getpixel((130, 470))[0] < 120  # the red box on the floor

    lamps()
    level()
    for calls, expected in [
        ("let node=scene.Node3D(); node.addChild(node)", "cycle"),
        ("let w=scene.World(); for i in 0..257 { w.addLight(Light3D()) }\nw.draw()", "256 local"),
        ("mesh.sphere(2,4)", "subdivisions"),
        ("let w=scene.World(); w.sky.hdr=true; w.sky.exposure=-1; w.draw()", "invalid exposure"),
        ("let w=scene.World(); w.sky.shadowCascades=5; w.draw()", "1 to 4 shadow cascades"),
        ("let w=scene.World(); w.sky.lampShadowSize=100; w.draw()", "power of two"),
        ("let w=scene.World(); w.sky.reflections=-1; w.draw()", "invalid reflections"),
        ("let b=mesh.Builder(); b.vertex(0,0,0); b.triangle(0,1,2); b.build()", "index out of range"),
        ("let w=scene.World(); w.camera.orthographicHeight=-2; w.draw()", "orthographic height"),
    ]:
        source = Path("invalid.rook")
        source.write_text("import three\nimport three.scene as scene\nimport three.mesh as mesh\n"
                          'fn main() { window(8, 8, "", 1)\n' + calls + "\n}\n")
        message = run(rook, "run", source, "--headless", status=1).stderr
        assert expected in message, message


with tempfile.TemporaryDirectory(prefix="castrel-world-") as directory:
    os.chdir(directory)
    world()
