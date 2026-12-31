# UI frame times

Build Castrel in Release mode. Use the same display driver, build and program on both runs.

```sh
python3 benchmarks/ui.py build/rook --renderer software --target vm --out cpu.json
python3 benchmarks/ui.py build/rook --scale 3 6 --modes canvas full --cases empty hud menu --out display.json
```

The program draws a 640 × 360 canvas. Scale 3 gives a 1080p window and 6 gives 4K. The canvas mode keeps the original rendering resolution. Full draws the entire game at window resolution on OpenGL. Headless runs leave out the window swap.

Each number is the median of five runs, each timing 180 frames after 30 warmup frames. The JSON includes each run and renderer counts. Draws and triangles are averages over the whole run including warmup. Uploads and readbacks are totals. Compare with the empty case for the cost of clearing and presenting. These are whole frames measured with a millisecond clock. Increase the frame count on fast machines.

The numbered cases lay out short labels. The other cases show a virtual list with 100,000 entries, a 5,000-line document, a changing score and a menu covering the canvas.
