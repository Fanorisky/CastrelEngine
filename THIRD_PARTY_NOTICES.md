# Third-party and bundled components

Castrel Engine, RookLang, and CastleVM are each licensed under the MIT License (see root [LICENSE](LICENSE) for Castrel Engine and the respective `LICENSE` files in the RookLang and CastleVM repositories).

## Pinned, vendored, and bundled components

| Component | Pinned or bundled version | License and notice status |
| --- | --- | --- |
| RookLang | `d5970773489465e429f13d603a30bb79cf1eeea6` (pinned in `deps/RookLang.tar.gz`) | MIT License (`LICENSE` embedded in `deps/RookLang.tar.gz`). |
| CastleVM | `06adb4340df7171d9322ccfe48e89e3e12e9b60f` (nested as `deps/CastleVM.tar.gz` inside `deps/RookLang.tar.gz`) | MIT License (`LICENSE` embedded in nested `deps/CastleVM.tar.gz`). |
| cgltf | Vendored `1.15` (`deps/cgltf/cgltf.h`, Git blob `78ea905f0230a36fae4b7ac69cd70a61296689f0`) | MIT License in [deps/cgltf/LICENSE](deps/cgltf/LICENSE) and at the end of [deps/cgltf/cgltf.h](deps/cgltf/cgltf.h). |
| jsmn | Embedded inside vendored `deps/cgltf/cgltf.h` | MIT License (notice embedded in [deps/cgltf/cgltf.h](deps/cgltf/cgltf.h)). |
| DejaVu Sans | Bundled `DejaVuSans.ttf` in `examples/workshop/assets/` and `examples/gltf-gallery/assets/` | Bitstream Vera Font License (DejaVu changes in public domain) in [examples/workshop/assets/DejaVu-LICENSE.txt](examples/workshop/assets/DejaVu-LICENSE.txt) and [examples/gltf-gallery/assets/DejaVu-LICENSE.txt](examples/gltf-gallery/assets/DejaVu-LICENSE.txt). |

## Header-only build dependency compiled into binary SDK artifacts

| Component | Usage | License and notice status |
| --- | --- | --- |
| nlohmann/json | System header `<nlohmann/json.hpp>` (`>= 3.9`), compiled into `libcastrel.a`, `rook`, `castlevm`, and bundled native executables | MIT License (not vendored in source tree; preserve upstream copyright and permission notice when distributing prebuilt binaries). |

## Dynamically linked external system libraries

The Linux SDK does not vendor or bundle these runtime libraries; they are supplied by the host or target platform:

| Library | Usage | Typical upstream license |
| --- | --- | --- |
| SDL3 (`libSDL3`) | Windowing, input, events, audio device output | zlib License |
| libpng (`libpng16`) and transitive zlib (`libz`) | PNG decoding and screenshot encoding (`zlib` is linked transitively by `libpng`, not included directly) | libpng License / zlib License |
| libjpeg (`libjpeg`) | JPEG image decoding | IJG / libjpeg-turbo licenses |
| FreeType (`libfreetype`) | TrueType/OpenType font loading and glyph rasterization | FreeType License (FTL) or GPLv2 |
| libsndfile (`libsndfile`) | WAV and OGG audio decoding | LGPL-2.1-or-later (dynamically linked; preserve dynamic linking or satisfy LGPL relinking requirements for binary distributions) |
| OpenGL / EGL (`libGL`, `<EGL/egl.h>`) | GPU rendering and offscreen context setup | System driver / Khronos headers |

CastrelEngine does not vendor or link `stb_*` libraries or `miniaudio`.

## Web/WASM and Android target build dependencies

These optional target builds are not bundled in the Linux SDK archive, but link additional or statically packaged third-party libraries into web bundles or Android APKs:

| Target | Dependencies packaged into output artifacts | License and notice considerations |
| --- | --- | --- |
| Web/WASM (`web/CMakeLists.txt`) | Emscripten ports `sdl3` (zlib), `libpng` (libpng), `libjpeg` (IJG / libjpeg-turbo), `freetype` (FTL / GPLv2), `zlib` (zlib), `libogg` (BSD-3-Clause), `libvorbis`/`vorbisfile` (BSD-3-Clause), plus header-only `nlohmann/json` (MIT), vendored `cgltf`/`jsmn` (MIT), and `CastleVM` (MIT) | Statically linked into the `.wasm` output; uses permissive `libogg`/`libvorbis` rather than `libsndfile`. Include upstream notices alongside distributed web builds. |
| Android (`android/CMakeLists.txt`, `android/vcpkg.json`) | `libSDL3.so` (zlib, built from SDL3 source), vcpkg `libpng`, `libjpeg-turbo`, `freetype`, `nlohmann-json`, and `libsndfile` (LGPL-2.1-or-later), plus vendored `cgltf`/`jsmn` (MIT), `CastleVM` (MIT), and any bundled game assets such as `DejaVuSans.ttf` (`DejaVu-LICENSE.txt`) | Default vcpkg Android triplets link `libsndfile` statically into `libmain.so`; before publishing an Android APK publicly, link `libsndfile` dynamically, satisfy LGPL-2.1 relinking obligations, or switch Android audio decoding to a permissive decoder, and ship all applicable notices. |

## Release archive verification

Both `deps/RookLang.tar.gz` (`d5970773...`) and its nested `deps/CastleVM.tar.gz` (`06adb434...`) embed their root MIT `LICENSE` files. `tools/check-release-clearance.sh` enforces this (along with required notices and a verified `SECURITY.md` reporting channel) in `.github/workflows/release.yml`.
