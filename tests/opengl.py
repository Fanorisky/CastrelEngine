"""Exercise actual GLSL, draw ordering and readback with a desktop GL context."""
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

rook, vm = sys.argv[1:]
repo = Path(__file__).resolve().parents[1]


def run(*args, status=0, env=None):
    result = subprocess.run([str(a) for a in args], capture_output=True, text=True,
                            timeout=90, env=env)
    if result.returncode != status:
        raise AssertionError(f"{args} returned {result.returncode}\n{result.stdout}\n{result.stderr}")
    return result


def capture(command, frames=1, renderer="gl", extra=()):
    target = Path("frame.png")
    target.unlink(missing_ok=True)
    p = run(*command, "--headless", "--frames", frames, "--renderer", renderer,
            "--render-stats", "--screenshot", target, *extra)
    assert f"Castrel renderer={renderer} frames={frames}" in p.stderr, p.stderr
    stats = {k: int(v) for k, v in re.findall(r"(\w+)=(\d+)", p.stderr)}
    if renderer == "gl":
        assert stats["readbacks"] == 1 and "Castrel OpenGL:" in p.stderr, p.stderr
    png = target.read_bytes()
    assert png.startswith(b"\x89PNG")
    return png, stats


def sample(calls):
    path = Path("sample.rook")
    path.write_text('fn main() { window(64, 48, "test", 2); clear(0x112233); ' +
                    calls + '; present() }\n')
    return rook, "run", path


def canvas():
    commands = ('rect(4, 2, 11, 8, 0x3300ff); circle(17, 23, 7, 0xff6020); '
                'pixel(63, 47, 0xffffff); text("VIEW", 26, 11, 0x40dfbf, 1); '
                'line(3, 38, 56, 38, 0xff2200)')
    basic = sample(commands)
    screen, stats = capture(basic)
    assert screen == capture(basic, renderer="software")[0]
    assert stats["draws"] == 1 and stats["triangles"] > 20
    raw = run(*basic, "--renderer", "gl", "--frames", 1, "--render-stats")
    assert "readbacks=0" in raw.stderr
    offscreen = dict(os.environ, SDL_VIDEO_DRIVER="offscreen", LIBGL_ALWAYS_SOFTWARE="1")
    run(*basic, "--renderer", "gl", "--headless", "--screenshot", "egl.png", env=offscreen)
    assert Path("egl.png").read_bytes() == screen
    dummy = dict(os.environ, SDL_VIDEO_DRIVER="dummy")
    fallback = run(*basic, "--frames", 1, "--render-stats", env=dummy)
    assert "renderer=software" in fallback.stderr
    assert "OpenGL 3.3 unavailable" in run(*basic, "--renderer", "gl", status=1, env=dummy).stderr
    assert "expected --renderer" in run(*basic, "--renderer", "other", status=1).stderr

    near = "triangle3D(-1,-1,2, 0,1,2, 1,-1,2, 28, 0xff0000)"
    far = "triangle3D(-2,-2,4, 0,2,4, 2,-2,4, 28, 0x00ff00)"
    crossing = "triangle3D(-1,-1,2, 0,1,-1, 1,-1,2, 28, 0x2040ff)"
    overlay = "rect(28, 20, 8, 8, 0xffffff)"
    def picture(*calls):
        return capture(sample("; ".join(calls)))[0]
    assert picture(near, far) == picture(far, near) == picture(near)
    assert picture(near) != picture(far)
    assert picture(crossing) != picture("clear(0x112233)")
    assert picture(near, "clear(0x112233)", far) == picture(far)
    assert picture(near, overlay) != picture(overlay, near)
    assert picture(near, overlay, far) == picture(near, overlay)
    bad = sample("triangle3D(0,0,1, 0,1,1, 1,0,1, 0, 0)")
    assert "focal length" in run(*bad, "--renderer", "gl", "--headless", status=1).stderr


def display():
    result = run(rook, "run", repo / "tests/cases/display.rook", "--renderer", "gl",
                 "--screenshot", "exit.png")
    assert result.stdout == "window\n"
    assert Path("shot é.png").read_bytes() == Path("exit.png").read_bytes()


def legacy():
    for name, frames in [("citadel", 3), ("relay", 14), ("moonkeep", 16)]:
        path = repo / "examples" / name
        options = []
        if name == "citadel":
            path = path.with_suffix(".rook")
        else:
            options = ["--assets", path / "assets", "--input", path / "perfect.input"]
        run(rook, "build", path, "-o", "legacy.rbc")
        run(rook, "build", "legacy.rbc", "--native", "-o", "legacy")
        image, stats = capture((rook, "run", path), frames, extra=options)
        assert image == capture((vm, "legacy.rbc"), frames, extra=options)[0]
        assert image == capture(("./legacy",), frames, extra=options)[0]
        assert len(image) > 1000
        if name == "citadel":
            assert stats["draws"] <= 3 * frames and stats["triangles"] >= 1000 * frames
        else:
            assert stats["uploads"] > 0


def indexed_scene():
    source = repo / "examples/gpu-scene.rook"
    assets = repo / "examples/gpu-scene/assets"
    run(rook, "build", source, "-o", "gallery.rbc")
    run(rook, "build", source, "--native", "-o", "gallery")
    commands = ((rook, "run", source), (vm, "gallery.rbc"), ("./gallery",))
    images = []
    for command in commands:
        image, stats = capture(command, extra=("--assets", assets))
        assert stats["draws"] == 2, stats
        assert stats["instances"] == 12, stats
        assert stats["uploads"] == 1 and stats["readbacks"] == 1, stats
        images.append(image)
    assert images[0] == images[1] == images[2]


def tile_maps():
    source = Path("tiles.rook")
    source.write_text("""import game
import game.tiles as tiles
fn main() {
    window(320, 180, "tiles", 1)
    let set = tiles.TileSet(texture("tiles.png"), 16, 16)
    let ground = tiles.TileLayer(set, 60, 20)
    for i in 0..1200 { ground.set(i % 60, i / 60, i * 7 % 9) }
    let shade = tiles.TileLayer(set, 60, 20)
    shade.fill(3)
    shade.offset = Vec2(7, 90)
    let cells = [1, 0, 2, 3]
    let small = TileMap(2, 2, 16, cells, set.image, 8)
    var x = -9.0
    while running() {
        x += 4.6
        if frame() == 2 { ground.set(3, 3, 0); cells[1] = 4 }
        clear(0x102030)
        camera(x, 3.4)
        let view = Box(x, 3.4, 320, 180)
        ground.draw(view)
        rect(20, 20, 30, 30, 0xff00ff)
        shade.draw(view)
        small.draw(view)
        assert(ground.drawn > 150, "count visible tiles")
        present()
    }
}
""")
    assets = ("--assets", repo / "examples/moonkeep/assets")
    screen, stats = capture((rook, "run", source), frames=4, extra=assets)
    # Three maps and a rectangle. Unchanged windows are not uploaded again.
    assert stats["draws"] == 16 and stats["uploads"] <= 13, stats
    assert screen == capture((rook, "run", source), 4, "software", assets)[0]

    # Every way to change a layer shows, also when the view stands still.
    source.write_text("""import game
import game.tiles as tiles
fn main() {
    window(320, 180, "changes", 1)
    let set = tiles.TileSet(texture("tiles.png"), 16, 16)
    let layers: [tiles.TileLayer] = []
    for i in 0..4 {
        let layer = tiles.TileLayer(set, 40, 40)
        layer.fill(2)
        layer.offset = Vec2(i * 80, 0)
        layers.push(layer)
    }
    let ids: [Int] = []
    for i in 0..1600 { ids.push(i % 5) }
    while running() {
        if frame() == 3 {
            layers[0].set(1, 1, 0)
            layers[1].fill(5)
            layers[2].load(ids)
            layers[3].autotile(2, 2, [1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 7])
        }
        clear(0x102030)
        for i in 0..4 { layers[i].draw(Box(i * 80, 0, 64, 100)) }
        if frame() >= 3 {
            assert(layers[0].drawn == 27 && layers[1].drawn == 28, "count changed tiles")
        }
        present()
    }
}
""")
    screen, stats = capture((rook, "run", source), frames=5, extra=assets)
    assert stats["draws"] == 20 and stats["uploads"] <= 9, stats
    assert screen == capture((rook, "run", source), 5, "software", assets)[0]


with tempfile.TemporaryDirectory(prefix="castrel GL ") as work:
    os.chdir(work)
    canvas()
    display()
    legacy()
    indexed_scene()
    tile_maps()
