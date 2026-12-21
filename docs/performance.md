# Performance measurements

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
