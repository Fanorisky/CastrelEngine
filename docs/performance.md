# Performance measurements

The 0.1.1 changes were measured against the 0.1.0 Castrel SDK using identical deterministic headless replays. The runner warmed each build three times, alternated baseline and candidate runs, then collected 20 samples per game and execution target. Screenshots and printed game results matched between revisions.

Measurements ran on Debian 13 with GCC 14.2 and CastleVM RBC 4. Native builds used the default `-O2` settings. The software renderer ran under SDL's headless driver. The OpenGL path was not included in these timing figures.

| Game | Target | 0.1.0 median (ms) | 0.1.1 median (ms) | Change | Allocations, 0.1.0 to 0.1.1 |
| --- | --- | ---: | ---: | ---: | ---: |

The bounded CastleVM register cache reduces allocations in each replay. These measurements describe this machine and build configuration. They do not establish a performance change on other CPUs or graphics devices.

Across 43 frames, the uploaded texture data decreased from 22.03 MB to 1.13 MB on both renderers, with pixel-identical output for each backend.
