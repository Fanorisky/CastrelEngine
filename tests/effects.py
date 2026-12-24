"""Verify post-processing, target isolation and the plain software fallback."""
import os
from pathlib import Path
import tempfile

from render_api import compare, rook, run


with tempfile.TemporaryDirectory(prefix="castrel-effects-") as directory:
    os.chdir(directory)
    for renderer, image, stats in compare("effects", Path.cwd()):
        assert image.getpixel((156, 94)) == (255, 0, 255), "HUD drawn after post-processing"
        if renderer == "gl":
            assert stats["readbacks"] == 1 and stats["instances"] == 1
            assert image.getpixel((0, 0))[1] < image.getpixel((60, 46))[1]  # vignette
            assert image.getpixel((96, 24))[1] > 50  # light spreads past the white block
            assert image.getpixel((100, 18))[0] < 200  # cyan tint
            for x, top, bottom in ((20, 8, 32), (20, 50, 84)):
                r, g, b = image.getpixel((x, top))
                assert g == b and abs(r * 2 - g) <= 2  # monochrome target tinted by final pass
                assert image.getpixel((x, bottom))[1] > g
        else:
            assert image.getpixel((20, 32)) == image.getpixel((96, 24)) == (16, 16, 32)
            assert image.getpixel((100, 18)) == (255, 255, 255)

    for mode, code, message in [
        ("software", "", "require OpenGL"),
        ("gl", "target.begin(); target.draw(0,0)", "read the active"),
        ("gl", "target.begin(); present()", "finish the active"),
        ("gl", "target.begin(); target.begin()", "cannot be nested"),
        ("gl", "target.dispose(); target.begin()", "invalid render target"),
        ("gl", "let fx=effects.PostProcess(); fx.bloom=-1; fx.apply()", "invalid post-processing"),
    ]:
        source = Path("invalid.rook")
        source.write_text('import three.effects as effects\nfn main() { window(8,8,"",1)\n'
                          'let target = effects.RenderTarget(4,4)\n' + code + '\n}\n')
        error = run(rook, "run", source, "--headless", "--renderer", mode, status=1).stderr
        assert message in error, error

    # Targets and filters are created again when Android replaces the context.
    source = Path("lost.rook")
    source.write_text("""import game
import three
import three.mesh as mesh
import three.scene as scene
import three.effects as effects
fn main() {
    window(100, 60, "", 1)
    let world = scene.World()
    world.addChild(mesh.cube())
    let target = effects.RenderTarget(32, 32)
    let post = effects.PostProcess()
    post.bloom = 1
    while running() {
        target.begin(); clear(0x224466); rect(4, 4, 20, 20, 0xffff00); target.end()
        clear(0); world.draw(); target.draw(4, 4); post.apply(); present()
    }
}
""")
    frames = []
    for lost in ("", "2"):
        os.environ["CASTREL_LOSE_CONTEXT"] = lost
        log = run(rook, "run", source, "--headless", "--renderer", "gl", "--frames", 4,
                  "--screenshot", "lost.png").stderr
        assert ("restoring graphics" in log) == bool(lost), log
        frames.append(Path("lost.png").read_bytes())
    assert frames[0] == frames[1], "restored effects differ"
