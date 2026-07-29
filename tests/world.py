"""Check the 3D scene graph, materials, cameras and lighting on both renderers."""
import os
from pathlib import Path
import tempfile

from PIL import Image
from render_api import compare, rook, run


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

    for calls, expected in [
        ("let node=scene.Node3D(); node.addChild(node)", "cycle"),
        ("let w=scene.World(); for i in 0..17 { w.addLight(Light3D()) }\nw.draw()", "16 local"),
        ("mesh.sphere(2,4)", "subdivisions"),
        ("let w=scene.World(); w.sky.hdr=true; w.sky.exposure=-1; w.draw()", "invalid exposure"),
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
