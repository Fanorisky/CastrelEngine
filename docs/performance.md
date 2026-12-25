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

## Changes in 1.1.0

The 1.1.0 changes were measured against the 1.0.0 Castrel SDK using identical deterministic headless replays. The runner warmed each build three times, alternated baseline and candidate runs, then collected 20 samples per game and execution target. Screenshots and printed game results matched between revisions.

Measurements ran on Debian 13 with GCC 14.2 and CastleVM RBC 4. Native builds used the default `-O2` settings. The software renderer ran under SDL's headless driver. The OpenGL path was not included in these timing figures.

| Game | Target | 1.0.0 median (ms) | 1.1.0 median (ms) | Change | Allocations, 1.0.0 to 1.1.0 |
| --- | --- | ---: | ---: | ---: | ---: |
| Moonkeep, 550 frames | Native | 493.271 | 507.904 | +3.0% | 2,401 to 780 |
| Moonkeep, 550 frames | CastleVM | 575.278 | 593.008 | +3.1% | 6,126 to 4,512 |
| Neon Relay, 820 frames | Native | 537.000 | 552.338 | +2.9% | 6,923 to 1,611 |
| Neon Relay, 820 frames | CastleVM | 593.410 | 626.979 | +5.7% | 8,563 to 3,258 |
| Citadel, 60 frames | Native | 220.642 | 209.332 | -5.1% | 469 to 410 |
| Citadel, 60 frames | CastleVM | 266.498 | 257.089 | -3.5% | 77,233 to 77,180 |

The bounded CastleVM register cache reduces allocations in each replay. The raster change improves this Citadel run while the two longer 2D game replays take slightly more time on this host. These measurements describe this machine and build configuration. They do not establish a performance change on other CPUs or graphics devices.

The Workshop replay also checks incremental font-atlas uploads. Across 43 frames, the uploaded texture data decreased from 22.03 MB to 1.13 MB on both renderers, with pixel-identical output for each backend.
