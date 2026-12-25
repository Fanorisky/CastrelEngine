# Third-party and bundled components

Castrel Engine, RookLang, and CastleVM are each licensed under the MIT License (see root [LICENSE](LICENSE) for Castrel Engine and the respective `LICENSE` files in the RookLang and CastleVM repositories).

## Pinned, vendored, and bundled components

| Component | Pinned or bundled version | License and notice status |
| --- | --- | --- |
| RookLang | 3.0.0 in the `deps/RookLang` submodule, including the registry and offline source bundles | MIT. See `share/licenses/RookLang/LICENSE` in the SDK. |
| Pinfall plugins | [mathx](https://github.com/Fanorisky/rook-mathx), [sqlite](https://github.com/Fanorisky/rook-sqlite), [box2d](https://github.com/Fanorisky/rook-box2d) 1.0.0 | MIT. The Git bundles include each project's LICENSE and third-party notices. Preserve those notices when packaging a consumer. |
| Box2D and SQLite | Box2D 3.1.1 and SQLite 3.50.4 from the native packages | [Box2D license](https://github.com/erincatto/box2d/blob/v3.1.1/LICENSE) (MIT) and [SQLite public domain dedication](https://sqlite.org/copyright.html). |
| CastleVM | 2.0.0 with RBC 9 in `deps/RookLang/deps/CastleVM` | MIT. See `share/licenses/CastleVM/LICENSE`. |
| Mbed TLS | 3.6.8, included by CastleVM | Apache-2.0. See `share/licenses/CastleVM/MbedTLS.txt`. |
| llhttp | 9.5.0, included by CastleVM | MIT. See `share/licenses/CastleVM/llhttp.txt`. |
| cgltf | Vendored `1.15` (`deps/cgltf/cgltf.h`, Git blob `78ea905f0230a36fae4b7ac69cd70a61296689f0`) | MIT License in [deps/cgltf/LICENSE](deps/cgltf/LICENSE) and at the end of [deps/cgltf/cgltf.h](deps/cgltf/cgltf.h). |
| jsmn | Embedded inside vendored `deps/cgltf/cgltf.h` | MIT License (notice embedded in [deps/cgltf/cgltf.h](deps/cgltf/cgltf.h)). |
| DejaVu Sans | Bundled `DejaVuSans.ttf` in `examples/workshop/assets/` and `examples/gltf-gallery/assets/` | Bitstream Vera Font License (DejaVu changes in public domain) in [examples/workshop/assets/DejaVu-LICENSE.txt](examples/workshop/assets/DejaVu-LICENSE.txt) and [examples/gltf-gallery/assets/DejaVu-LICENSE.txt](examples/gltf-gallery/assets/DejaVu-LICENSE.txt). |

## Header-only build dependency compiled into binary SDK artifacts

| Component | Usage | License and notice status |
| --- | --- | --- |
| nlohmann/json | System header `<nlohmann/json.hpp>` (`>= 3.9`), compiled into `libcastrel.a`, `rook`, `castlevm`, and bundled native executables | MIT. Keep the copyright and permission notice from `share/licenses/nlohmann-json/LICENSE` with distributed binaries. |

## Libraries built into the Linux SDK

Release archives use `CASTREL_PORTABLE`, which puts these libraries into `libcastrel.a`, the SDK executables, and native games built with it. Keep their notices with distributed binaries. Other builds link the system libraries.

| Library | Version | License |
| --- | --- | --- |
| SDL3 | 3.4.22, built by `tools/linux-sdl.sh` | zlib License. See `share/licenses/SDL3/LICENSE.txt` in the SDK. |
| libjpeg-turbo | The Ubuntu 24.04 package | IJG and BSD-3-Clause. See `share/licenses/libjpeg-turbo/LICENSE` in the SDK. |

## Libraries next to the Windows executables

The Windows SDK contains unmodified DLLs from the MSYS2 MINGW64 packages of SDL3, libpng, libjpeg-turbo, FreeType, libsndfile and the libraries those need, along with the GCC runtime. `share/licenses` in that SDK has the license of each package, and [MSYS2](https://packages.msys2.org/) publishes their sources. libsndfile, mpg123 and LAME use the LGPL. You can replace their DLLs.

## Dynamically linked external system libraries

The Linux SDK does not bundle these runtime libraries; they are supplied by the host or target platform:

| Library | Usage | Typical upstream license |
| --- | --- | --- |
| libpng (`libpng16`) and transitive zlib (`libz`) | PNG decoding and screenshot encoding (`zlib` is linked transitively by `libpng`, not included directly) | libpng License / zlib License |
| FreeType (`libfreetype`) | TrueType/OpenType font loading and glyph rasterization | FreeType License (FTL) or GPLv2 |
| libsndfile (`libsndfile`) | WAV and OGG audio decoding | LGPL-2.1-or-later (dynamically linked; preserve dynamic linking or satisfy LGPL relinking requirements for binary distributions) |
| OpenGL / EGL (`libGL`, `<EGL/egl.h>`) | GPU rendering and offscreen context setup | System driver / Khronos headers |

CastrelEngine does not vendor or link `stb_*` libraries or `miniaudio`.

## Web/WASM and Android target build dependencies

The release SDK includes the web runtime with its notices in `share/castrel/web/licenses`, and `rook build --target web` copies them next to every game. It includes the Android runtime with its notices in `share/castrel/android/licenses`, and `rook build --target android` copies them into every package. Both link additional or statically packaged third-party libraries into web bundles or Android APKs:

| Target | Dependencies packaged into output artifacts | License and notice considerations |
| --- | --- | --- |
| Web/WASM (`web/CMakeLists.txt`) | Emscripten ports `sdl3` (zlib), `libpng` (libpng), `libjpeg` (IJG / libjpeg-turbo), `freetype` (FTL / GPLv2), `zlib` (zlib), `libogg` (BSD-3-Clause), `libvorbis`/`vorbisfile` (BSD-3-Clause), plus header-only `nlohmann/json` (MIT), vendored `cgltf`/`jsmn` (MIT), and `CastleVM` (MIT) | Statically linked into the `.wasm` output; uses permissive `libogg`/`libvorbis` rather than `libsndfile`. Include upstream notices alongside distributed web builds. |
| Android (`android/CMakeLists.txt`, `android/vcpkg.json`) | `libSDL3.so` (zlib, built from SDL3 source), vcpkg `libpng`, `libjpeg-turbo`, `freetype`, `nlohmann-json`, `libogg` (BSD-3-Clause), and `libvorbis`/`vorbisfile` (BSD-3-Clause), plus vendored `cgltf`/`jsmn` (MIT), `CastleVM` (MIT), and any bundled game assets such as `DejaVuSans.ttf` (`DejaVu-LICENSE.txt`) | Default vcpkg Android triplets link these libraries statically into `libmain.so`. Audio uses permissive `libogg`/`libvorbis` rather than `libsndfile`. Ship all applicable notices with a public APK. |

## Release archive verification

The source archive includes the exact Git revisions, source trees and MIT
licenses for RookLang and CastleVM. The release gate checks both pins,
the required notices and the GitHub reporting channel. Web and Android
distributions must also include notices for CastleVM's static dependencies.
