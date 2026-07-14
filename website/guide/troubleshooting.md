# Troubleshooting

## Messages

| Message | Cause and fix |
| --- | --- |
| `call window() before using the game API` | An image, sound, mesh or other engine object was created too early, often as the start value of a field. Create it in `init()` |
| `unbound native function: castrel...` | Same cause, in a program that never opens a window. Call `run` or `window` first |
| `asset unavailable: hero.png` | The file is not in the assets folder. The message shows the folder that was searched. Upper and lower case matter |
| `unbalanced canvas pop` | More `pop` than `push`. Check early `return` statements in `draw` |
| `canvas state stack overflow` | A `push` without `pop` in every frame |
| `index 3 out of bounds for length 1` | An array has fewer elements than expected |
| `expected Int, got Float` | A position is a `Float` and the value must be whole. Wrap it in `int(...)` |
| `instruction limit exceeded` | An endless loop, or a `--limit` that is too low |
| `module 'game' not found` | This `rook` comes from Rook alone. Use the one from the [Castrel SDK](/guide/installation) |

## Behavior

**The animation is stuck on its first frame.** `animate` or `play` is called in every step and starts over. Call it only when the animation changes.

**A press is missed or counted twice.** Read input in `update`, not in `draw`.

**The game runs faster on another computer.** Multiply movement by `dt` in `update`, and do not move things in `draw`.

**The player falls through thin floors.** Limit the fall speed or make the floor thicker. See [collisions](/guide/collisions#stop-at-walls).

**Pixel art looks uneven.** Set the scale mode to `"integer"`. See [window and display](/guide/window).

**A menu does not react.** Call `root.update()` in every step, and check that the root has a `width` and `height`.

**A menu closes and the game quits as well.** Both react to **Esc**. A `ui.Dialog` handles this by itself. For your own menu, call `input.claim("escape")` when it closes, or set `config.quitOnEscape = false`.

**A key does nothing.** Run `rook check`. It warns about key names that do not exist.

**Arrow keys or the stick move the focus during the game.** Set `root.focus.navigation = false` for buttons on top of the game.

**Text has no lowercase letters.** The built-in font has only capitals. [Load a font](/guide/text).

**There is no sound in the browser.** Browsers wait for the first click or key press.

**3D has no shadows or bloom.** The software renderer is active. Start with `--renderer gl` to see why OpenGL fails. See [renderers](/guide/performance#renderers).

**A metal object is dark.** Metals show only highlights and ambient light. See [materials](/guide/materials#metals-look-dark).

**The web build shows an empty page when opened as a file.** Browsers need a web server. Use `rook run --target web`.

## Ask for help

Open an [issue on GitHub](https://github.com/Fanorisky/CastrelEngine/issues) with the smallest program that shows the problem, the output of `rook --version`, your operating system and the output of `--render-stats`.
