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
    for calls, expected in [
        ("let node=scene.Node3D(); node.addChild(node)", "cycle"),
        ("let w=scene.World(); for i in 0..17 { w.addLight(Light3D()) }\nw.draw()", "16 local"),
        ("let n=mesh.cube(); n.scale.x=0; let w=scene.World(); w.addChild(n); w.draw()", "non-singular"),
        ("mesh.sphere(2,4)", "subdivisions"),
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
