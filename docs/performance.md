# Performance measurements

## Time per frame

These scenes ran on a shared Linux virtual machine with an Intel Xeon at 2.10 GHz. This machine has no graphics processor, so the test replaces the drawing functions of OpenGL and WebGL with empty ones after the first frames. The times are therefore the processor time of game and engine for one frame in milliseconds, without the driver. Each value is the median of three runs. The desktop column uses the JIT compiler in a window, and the web column WebGL 2 in headless Chromium.

| Scene | Desktop | Web | Draw calls |
| --- | ---: | ---: | ---: |
| 20,000 sprites as nodes | 2.90 | 4.17 | 1 |
| 20,000 sprites in a sprite batch | 0.80 | 1.02 | 1 |
| 20,000 particles | 0.73 | 0.86 | 1 |
| 5,000 meshes as nodes | 1.41 | 1.77 | 2 |
| 5,000 meshes in a mesh batch | 0.35 | 0.63 | 2 |
| 5,000 meshes with shadows | 1.48 | 1.98 | 3 |
| 500 texts that change, with a font | 0.72 | 1.38 | 1 |
| 500 texts that change, with `text` | 1.49 | 0.66 | 1 |
| Tile layer of 256 × 256 cells | 0.003 | 0.008 | 1 |

- Every scene moves or changes its objects in every frame.
- The build for browsers without JavaScript Promise Integration takes up to 30% more time.
- The scenes test one feature each. They do not predict the frame rate of a game.
