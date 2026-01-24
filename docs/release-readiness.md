# M12 release readiness and exit criteria

This document tracks evidence-based exit criteria across `CastrelEngine`, `RookLang`, and `CastleVM` before public release and distribution. See also [platform-runtime-decision.json](platform-runtime-decision.json), [performance.md](performance.md), [THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md), and [SECURITY.md](../SECURITY.md).

## Technical exit criteria

| Workstream | Exit criterion | Current status | Evidence |
| --- | --- | --- | --- |
| RookLang toolchain, package manager & benchmarks | Git-based package manager (`rook.lock`, cache, strict admission), schema v2 benchmark provenance, docs, MIT `LICENSE` packaging, and relocated SDK pass | Verified | `39/39` CTests passing in `/root/RookLang/build` (`pkg_unit`, `pkg_e2e`, `benchmark_provenance`, `documentation`, `sdk_distribution` verifying `LICENSE` + `SECURITY.md`) against pinned CastleVM `7befb633`. |
| CastleVM runtime & GC profiling | CLI `--profile` GC event output, runtime suite, MIT `LICENSE` packaging, and relocated SDK pass | Verified | `21/21` CTests passing in `/root/CastleVM/build` (`profile_gc_assemble`, `profile_gc_cli`, `profile_gc_quiet`, `runtime_gcprofile`, `sdk_distribution` verifying `LICENSE` + `SECURITY.md`). |
| Licensing, notices, security & release gate | MIT `LICENSE` across all 3 repos and pinned archives, accurate third-party audit, consistent policy docs, and gated release workflow | Archive licenses cleared; `SECURITY.md` gate active | Standard MIT [LICENSE](../LICENSE) in `CastrelEngine`, `RookLang` (`53147bda`), and `CastleVM` (`7befb633`), embedded in `deps/RookLang.tar.gz` and nested `deps/CastleVM.tar.gz`; `tools/check-release-clearance.sh` passes all archive license and notice checks and blocks tagged releases only on `SECURITY.md` verification. |

## Remaining pre-tag release steps

All three repositories (`CastrelEngine`, `RookLang`, and `CastleVM`) and pinned source archives (`deps/RookLang.tar.gz`, nested `deps/CastleVM.tar.gz`) carry standard MIT `LICENSE` files. Before tagging a public release, complete the following items:

1. **Verified security reporting channel** (enforced by `tools/check-release-clearance.sh` and `.github/workflows/release.yml`): Confirm whether GitHub Private Vulnerability Reporting is enabled on `Fanorisky/CastrelEngine`, `Fanorisky/RookLang`, and `Fanorisky/CastleVM` (and/or specify an official maintainer security email), then update [SECURITY.md](../SECURITY.md) across all three repositories to remove the unverified-setting notice.
2. **Android public APK `libsndfile` compliance**: Before publishing an Android APK publicly, link `libsndfile` (LGPL-2.1-or-later) dynamically, satisfy LGPL-2.1 relinking obligations, or switch Android audio decoding to a permissive decoder (such as `libogg`/`libvorbis` used by `web/`), and package all bundled third-party notices in the APK.
3. **CI runner check for Ubuntu 26.04**: Confirm GitHub Actions runner availability for `ubuntu-26.04` (selected for official `libsdl3-dev` packages) when enabling `.github/workflows/ci.yml` and `.github/workflows/release.yml`.
