# Release checks

## Dependencies

The public Castrel repository pins RookLang as a submodule, and RookLang
pins CastleVM. Run `git submodule update --init --recursive` in a checkout.
Check the active revisions with `git submodule status --recursive`. Source
packages include both trees with a `.revision` file at each dependency root.

| Target | Required verification |
| --- | --- |
| Desktop | Run the Release and sanitizer test suites. Compare source, RBC and native replays on software and OpenGL. |
| Linux SDK | Run `sdk_distribution` to relocate the archives, check the registry on a cold cache, build a C++ host and exercise all five demo bundles. |
| Browser | Build `tools/web-runtime.sh`, then Moonkeep with `rook build --target web`, and run `web/verify.mjs` on the result. Check WebGL2 output, frame progression, input response and browser errors. |
| Android | Run `android/build.sh` with the matching desktop compiler. Use [`android/verify.py`](https://github.com/Fanorisky/CastrelEngine/tree/main/android#verifying-on-the-android-emulator) to test touch, backgrounding, scene recovery and continued animation. |

## Before tagging

- Run `tools/check-release-clearance.sh` with curl and jq before tagging. It
  checks the MIT licenses in both submodules, bundled notices and
  the private reporting forms for [Castrel](https://github.com/Fanorisky/CastrelEngine/security/advisories/new),
  [Rook](https://github.com/Fanorisky/RookLang/security/advisories/new) and
  [CastleVM](https://github.com/Fanorisky/CastleVM/security/advisories/new). An API failure or disabled reporting
  blocks the release. The tag workflow repeats this check.
- The release workflow builds the Linux SDK on Ubuntu 24.04, the oldest
  supported system, with a static SDL3 and libjpeg (`CASTREL_PORTABLE`).
  `tools/check-linux-sdk.sh` then checks the archives in clean Ubuntu 24.04 and
  Debian 13 containers, and only archives that pass reach the draft. Check the
  [current workflow results](https://github.com/Fanorisky/CastrelEngine/actions/workflows/ci.yml)
  for the commit being tagged.
- Android debug APKs are for testing. Before publishing an APK, include
  the applicable notices described in [third-party notices](../THIRD_PARTY_NOTICES.md).
