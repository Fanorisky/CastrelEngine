# Castrel Workshop

Castrel Workshop is an interactive sample for the Castrel Engine game API. Its Rook project combines editable UTF-8 text, controller-aware focus, themed UI, and a deterministic 2D particle system.

## Run

From the Castrel Engine checkout, use the compiler built with Castrel's platform modules.

```sh
rook run examples/workshop
```

The native software renderer works in a window and in headless runs. OpenGL is available with the same command and a compatible graphics driver.

## Controls

- Press Tab to move focus through the editor, palette tabs, emission slider, toggle, and pulse button.
- Use the arrow keys or the first gamepad's left stick to move the emitter across the preview.
- Press Space or the gamepad's A button to emit a particle burst when a control does not own focus.
- Click a control to edit it. Text input supports UTF-8, caret movement, selection, deletion, and dragging.
- Press Escape or gamepad B to leave a control. Press Escape again to quit.

The tabs change particle color, the slider adjusts continuous emission, and the checkbox starts or pauses the stream. The pulse button triggers a separate burst.

## Replay

Run the checked-in replay on the software renderer.

```sh
rook run examples/workshop --headless --renderer software --frames 42 \\
  --input tests/cases/workshop.input --screenshot build/workshop.png
```

The replay exercises pointer input, Unicode text, keyboard and gamepad navigation, selection, tabs, and a particle pulse. The CTest target `workshop_demo` checks Rook source, CastleVM, optimized native, and checked native output on software and OpenGL.

## Font license

The bundled DejaVu Sans font is unmodified. Keep `assets/DejaVu-LICENSE.txt` alongside the font when redistributing this example.
