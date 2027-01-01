# UI frame times

Build Castrel in Release mode. Use the same display driver, build and program on both runs.

```sh
python3 benchmarks/ui.py build/rook --renderer software --target vm --out cpu.json
python3 benchmarks/ui.py build/rook --scale 3 6 --modes canvas full --cases empty hud menu --out display.json
```

The program draws a 640 × 360 canvas. Scale 3 gives a 1080p window and 6 gives 4K. The canvas mode keeps the original rendering resolution. Full draws the entire game at window resolution on OpenGL. Headless runs leave out the window swap.

Each number is the median of five runs, each timing 180 frames after 30 warmup frames. The JSON includes each run and renderer counts. Draws and triangles are averages over the whole run including warmup. Uploads and readbacks are totals. Compare with the empty case for the cost of clearing and presenting. These are whole frames measured with a millisecond clock. The `process_ms` field also records wall time for the entire process, including startup, warmup and shutdown. Compare it with the timed frames to spot short runs dominated by startup or queued GPU work. Increase the frame count if the numbers disagree. These timings include CPU work and exclude the window swap.

The numbered cases lay out short labels. The other cases show a virtual list with 100,000 entries, a 5,000-line document, a changing score and a menu covering the canvas.

## Compare rendering paths

```sh
python3 benchmarks/ui.py build/rook --target vm --renderer software --modes canvas layout --out layout.json
python3 benchmarks/ui.py build/rook --scale 3 --cases curves menu --modes split analytic cached --out panels.json
python3 benchmarks/ui.py build/rook --scale 3 6 --cases empty scene --modes full split fractional auto adaptive --out world.json
```

| Mode | World | UI |
| --- | --- | --- |
| canvas | 1× | Inherits the canvas, measures on update and draw |
| layout | 1× | Inherits the canvas, reuses static layout |
| full | Native | Native |
| split | 1× | Native |
| fractional | 1× | Up to 1.5× |
| auto | 1× | Up to the default UI budget |
| adaptive | Adaptive between 0.5× and 1× | Native |
| analytic | 1× | Native with smooth curves |
| cached | 1× | Native with a GPU copy of the static panel |

The scene draws twelve overlapping translucent disks behind a changing HUD. The curves case draws 100 rounded rectangles and 100 disks. It always redraws them, including in cached mode. The HUD and scene always measure and paint their changing content. All modes except canvas reuse layout on static roots. Software always renders at canvas resolution.

A headless canvas run has fewer output pixels than a split run. Use full and split at the same scale to compare frame times at matching output sizes. Check uploads and readbacks as well as elapsed time. Adaptive needs several 40-frame windows to change resolution. Run it long enough to observe the changes.

## Collection pauses

```sh
python3 benchmarks/gc.py build/rook --out gc.json
python3 benchmarks/gc.py build/rook --live 1000000 --renderer gl --paced --vsync --frames 390 --out paced.json
```

The test keeps an array of four-field objects alive. It writes 20,000 objects per tick into 1,024 slots, either replacing or reusing them. With replacement it compares a disabled heap slice and the default 250 microseconds. At zero, allocation and full collections still reclaim objects.

Each trial uses the normal JIT and skips 30 startup frames. The headless run checks that all variants produce the same result. In paced mode the number of simulation steps can vary with the display. Check the tick counts before comparing the checksums.

The JSON includes P99 frame time and total heap sweep time. Each GC frame time sums the full collection pauses during that frame. The software canvas helps isolate CPU work. These dense scalar records are a favorable case for whole-block marking. An object graph with outgoing references still needs individual tracing.
