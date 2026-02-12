# M12 release readiness and exit criteria

This document tracks evidence-based exit criteria across `CastrelEngine`, `RookLang`, and `CastleVM` before public release and distribution. See also [platform-runtime-decision.json](platform-runtime-decision.json), [performance.md](performance.md), [THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md), and [SECURITY.md](../SECURITY.md).

## Technical exit criteria

| Workstream | Exit criterion | Current status | Evidence |
| --- | --- | --- | --- |
| RookLang toolchain, package manager & benchmarks | Git-based package manager (`rook.lock`, cache, strict admission), schema v2 benchmark provenance, docs, MIT `LICENSE` packaging, and relocated SDK pass | Verified | `39/39` CTests passing in `/root/RookLang/build` (`pkg_unit`, `pkg_e2e`, `benchmark_provenance`, `documentation`, `sdk_distribution` verifying `LICENSE` + `SECURITY.md`) against pinned CastleVM `7befb633`. |
| CastleVM runtime & GC profiling | CLI `--profile` GC event output, runtime suite, MIT `LICENSE` packaging, and relocated SDK pass | Verified | `21/21` CTests passing in `/root/CastleVM/build` (`profile_gc_assemble`, `profile_gc_cli`, `profile_gc_quiet`, `runtime_gcprofile`, `sdk_distribution` verifying `LICENSE` + `SECURITY.md`). |
| Licensing, notices, security & release gate | MIT `LICENSE` across all 3 repos and pinned archives, accurate third-party audit, consistent policy docs, and gated release workflow | Private reporting enabled on CastrelEngine | Standard MIT [LICENSE](../LICENSE) in `CastrelEngine`, `RookLang` (`53147bda`), and `CastleVM` (`7befb633`), embedded in `deps/RookLang.tar.gz` and nested `deps/CastleVM.tar.gz`; `tools/check-release-clearance.sh` checks licenses, notices, the reporting URL and the live status of private reporting. |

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
