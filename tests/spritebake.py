"""Bake a model into a sprite sheet, read the sheet with the sheets package and draw it."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from PIL import Image

rook, vm = map(str, sys.argv[1:])
repo = Path(__file__).resolve().parents[1]
tool, sheets = repo / "examples/spritebake", repo / "deps/RookLang/examples/sheets"

GAME = """import data as hero
import game
import game.sprites as sprites
import sheets

fn clip(name: String, source: sheets.Animation, image: Int) -> sprites.Clip {
    let frames: [sprites.Region] = []
    for r in source.frames {
        frames.push(sprites.Region(image, r.x, r.y, r.width, r.height, r.left, r.top, r.fullWidth, r.fullHeight))
    }
    return sprites.Clip(name, frames, 1, source.loop, source.durations)
}
fn main() {
    window(200, 100, "sheet", 1)
    clear(0x204060)
    let image = texture(hero.image)
    let clips = hero.animations()
    let walk = clips.walk_right
    let pivot = Vec2(walk.frames[0].pivotX / walk.frames[0].fullWidth, walk.frames[0].pivotY / walk.frames[0].fullHeight)
    for i in 0..2 {
        let body = sprites.Sprite2D(sprites.full(image))
        let animator = sprites.Animator(body)
        animator.add(clip("walk", walk, image))
        animator.add(clip("slash", clips.slash_down, image))
        animator.play("walk")
        animator.update(walk.duration() + walk.durations[0] * 1.5)
        assert(animator.index == 1, "frame ${animator.index}")
        body.pivot = pivot
        body.flipX = i == 1
        body.position = Vec2(50 + i * 100, 80)
        body.drawTree()
        animator.play("slash")
        animator.update(60)
        assert(animator.index == clips.slash_down.frames.length - 1 && !animator.playing, "end")
    }
    print("${walk.frames.length} ${walk.loop} ${clips.slash_down.loop} ${pivot.x * 48} ${pivot.y * 48}")
}
"""


def run(*args, status=0, **options):
    result = subprocess.run(list(map(str, args)), text=True, capture_output=True, timeout=240, **options)
    assert result.returncode == status, f"{args}\n{result.stdout}\n{result.stderr}"
    return result


with tempfile.TemporaryDirectory(prefix="castrel-bake-") as temp:
    work = Path(temp)
    os.chdir(work)
    options = ("-o", "hero", "--clips", "walk,slash", "--once", "slash", "--directions", "4", "--pitch", "30", "--size", "48",
               "--colors", "12", "--dither", "0.3", "--crease", "1a1026")
    results = []
    run(rook, "build", tool, "-o", "bake.rbc", "--offline")
    for command in ((rook, "run", tool, "--offline"), (rook, "run", tool, "--offline"), (vm, "bake.rbc"),
                    (vm, "bake.rbc", "--limit", 4000000000)):
        output = run(*command, "--headless", "--renderer", "gl", "--", tool / "assets/hero.glb", *options).stdout
        results.append((Path("hero.png").read_bytes(), Path("hero.json").read_text(), output))
    assert all(result == results[0] for result in results)
    sheet, atlas = json.loads(results[0][1]), Image.open("hero.png").convert("RGBA")
    assert len({pixel[:3] for _, pixel in atlas.getcolors(4096) if pixel[3]}) <= 13
    names = [tag["name"] for tag in sheet["meta"]["frameTags"]]
    assert names == [f"{clip}_{way}" for clip in ("walk", "slash") for way in ("down", "left", "up", "right")], names
    # The figure fills the picture and never touches its edge.
    boxes = [frame["spriteSourceSize"] for frame in sheet["frames"]]
    for low, size in (("x", "w"), ("y", "h")):
        assert min(b[low] for b in boxes) >= 0 and max(b[low] + b[size] for b in boxes) <= 48
    assert max(max(b["x"] + b["w"] for b in boxes) - min(b["x"] for b in boxes),
               max(b["y"] + b["h"] for b in boxes) - min(b["y"] for b in boxes)) >= 45

    (work / "game/src").mkdir(parents=True)
    (work / "game/assets").mkdir()
    for name in ("hero.png", "hero.json"):
        shutil.copy(name, "game/assets")
    Path("game/rook.json").write_text(json.dumps({"name": "sheet", "entry": "src/main.rook", "dependencies": {
        "sheets": os.path.relpath(sheets, work / "game")}}))
    Path("game/src/data.rook").write_text('import sheets\n@generate sheets.json("hero.json")\n')
    Path("game/src/main.rook").write_text(GAME)
    printed = run(rook, "run", "game", "--headless", "--renderer", "software", "--screenshot", "shot.png").stdout.split()
    assert printed[:3] == ["8", "true", "false"], printed
    tag = next(tag for tag in sheet["meta"]["frameTags"] if tag["name"] == "walk_right")
    frame = sheet["frames"][tag["from"] + 1]
    box, source = frame["frame"], frame["spriteSourceSize"]
    whole = Image.new("RGBA", (48, 48))
    whole.paste(atlas.crop((box["x"], box["y"], box["x"] + box["w"], box["y"] + box["h"])), (source["x"], source["y"]))
    shot = Image.open("shot.png").convert("RGB")
    px, py = float(printed[3]), float(printed[4])
    for i, picture in enumerate((whole, whole.transpose(Image.Transpose.FLIP_LEFT_RIGHT))):
        wrong = 0
        for y in range(48):
            for x in range(48):
                pixel = picture.getpixel((x, y))
                found = shot.getpixel((round(50 + i * 100 - px) + x, round(80 - py) + y))
                wrong += found != (pixel[:3] if pixel[3] else (32, 64, 96))
        assert wrong == 0, (i, wrong)

    for words, message in ((("a.glb",), "name a model and an output"), (("a.glb", "-o", "x"), "a.glb"),
                           ((tool / "assets/hero.glb", "-o", "x", "--clips", "fly"), "no clip fly, only idle, walk, run, slash"),
                           ((tool / "assets/hero.glb", "-o", "x", "--size", "big"), "--size needs a number, not big")):
        error = run(rook, "run", tool, "--offline", "--headless", "--renderer", "gl", "--", *words, status=1).stderr
        assert message in error, error
