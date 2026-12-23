# M12 release readiness and exit criteria

This document tracks evidence-based exit criteria across `CastrelEngine`, `RookLang`, and `CastleVM` before public release and distribution. See also [platform-runtime-decision.json](platform-runtime-decision.json), [performance.md](performance.md), [THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md), and [SECURITY.md](../SECURITY.md).

## Technical exit criteria

| Workstream | Exit criterion | Current status | Evidence |
| --- | --- | --- | --- |
| RookLang toolchain, package manager & benchmarks | Git-based package manager (`rook.lock`, cache, strict admission), schema v2 benchmark provenance, docs, MIT `LICENSE` packaging, and relocated SDK pass | Verified | `39/39` CTests passing in `/root/RookLang/build` (`pkg_unit`, `pkg_e2e`, `benchmark_provenance`, `documentation`, `sdk_distribution` verifying `LICENSE` + `SECURITY.md`) against pinned CastleVM `06adb434`. |
| CastleVM runtime & GC profiling | CLI `--profile` GC event output, runtime suite, MIT `LICENSE` packaging, and relocated SDK pass | Verified | `21/21` CTests passing in `/root/CastleVM/build` (`profile_gc_assemble`, `profile_gc_cli`, `profile_gc_quiet`, `runtime_gcprofile`, `sdk_distribution` verifying `LICENSE` + `SECURITY.md`). |
| CastrelEngine Linux desktop (SDL3) | Direct SDL3 migration, `Device::present` pixel-size guard, fractional relative mouse accumulation, Release `28/28` CTests without `/tmp` SDK flag leaks | Verified | Clean Release build (`54/54` targets, `0` warnings) passed `28/28` CTests (`controller`, `input_api`, `opengl`, `render_api`, `gltf_api`, `world_api`, `effects_api`, `workshop_demo`, `gltf_gallery`, `documentation`, `extension_contract`, `sdk_distribution`) with zero `/tmp` paths in installed SDK flags; re-verified against re-pinned RookLang `d5970773`. |
| CastrelEngine Web/WASM (Emscripten + WebGL2) | Real Castrel Rook game compiled and verified running in headless Chromium/Playwright with zero console/page errors and rendered frames | Verified | `examples/moonkeep` compiled to `.rbc` and built via `web/build.sh`; independent `web/verify.mjs` check confirmed WebGL 2.0 active, frames advancing (`17 -> 74`), `nonBlackRatio=1.0`, `pixelDiffRatio=0.3403` after gameplay input, `0` console/page/fatal errors, and desktop build unbroken. |
| CastrelEngine Android (SDL3) | Real Castrel Rook game APK with touch input and lifecycle handling, verified on emulator | Verified | `examples/workshop` compiled to `.rbc` and built via `android/build.sh` (`arm64-v8a` APK with `libSDL3.so`, `libmain.so`, staged assets, and `DejaVu-LICENSE.txt`); live Android API 36 emulator confirmed cold launch, touch input UI/particle response, background/foreground pause/resume without PID loss or crash/ANR, and desktop build/tests unbroken. |
| Licensing, notices, security & release gate | MIT `LICENSE` across all 3 repos and pinned archives, accurate third-party audit, consistent policy docs, and gated release workflow | Private reporting enabled on CastrelEngine | Standard MIT [LICENSE](../LICENSE) in `CastrelEngine`, `RookLang` (`d5970773`), and `CastleVM` (`06adb434`), embedded in `deps/RookLang.tar.gz` and nested `deps/CastleVM.tar.gz`; `tools/check-release-clearance.sh` checks licenses, notices, the reporting URL and the live status of private reporting. |

## Release checks

- Run `tools/check-release-clearance.sh` with curl and jq before tagging. It
  checks the MIT licenses in both nested source archives, bundled notices and
  the [private reporting form](https://github.com/Fanorisky/CastrelEngine/security/advisories/new)
  for all components shipped with Castrel. An API failure or disabled reporting
  blocks the release. The tag workflow repeats this check.
- The Linux SDK and source release jobs run on Ubuntu 26.04. They use the SDL3
  offscreen driver with Mesa EGL for OpenGL tests. Check the
  [current workflow results](https://github.com/Fanorisky/CastrelEngine/actions/workflows/ci.yml)
  for the commit being tagged.
- Android debug APKs are for testing. Before publishing an APK, meet the
  LGPL-2.1 relinking obligations for statically linked libsndfile or use a
  different linking or decoding strategy. Include the applicable notices
  described in [third-party notices](../THIRD_PARTY_NOTICES.md).
