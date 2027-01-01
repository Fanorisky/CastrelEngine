# Command reference

Every command takes a project folder or a file, and uses the current folder when you leave it out. `rook --help` prints a short version of this page.

## Create and check

| Command | Result |
| --- | --- |
| `rook new NAME --game` | A game project with a window, input and a test |
| `rook new NAME` | A program without graphics |
| `rook new NAME --lib` | A library that other projects can import |
| `rook new NAME --plugin` | A library with C code |
| `rook check` | Find errors without running |
| `rook fmt` | Format the source. `--check` only lists files that need it |
| `rook doc` | Write HTML pages from `///` comments to `out/doc` |
| `rook lsp` | [Language server](/guide/debugging#errors-while-you-type) for editors |
| `rook doctor` | List the tools that each platform needs and what is missing. Add `android` or `web` for one platform |
| `rook upgrade` | Update an installed SDK. For a [source build](/guide/installation#update), pull and rebuild |

## Run

```sh
rook run demo --watch
rook run demo --headless --frames 600 --input play.input --screenshot end.png
```

| Option | Effect |
| --- | --- |
| `--watch` | [Reload](/guide/debugging#hot-reload) changed code and assets |
| `--assets DIR` | Load assets from another folder |
| `--renderer auto`, `gl` or `software` | Choose the [renderer](/guide/performance#renderers) |
| `--render-stats` | Print the renderer and draw counts at exit |
| `--headless` | Run without a window or sound |
| `--frames N` | Stop after N frames |
| `--input FILE` | Play a [replay](/guide/testing#replays) |
| `--screenshot FILE.png` | Save the last frame |
| `--profile` | Use the interpreter to count instructions and time each function. For JIT runs, [record frame times](/guide/frame-times) |
| `--interpret` | Do not make machine code |
| `--limit N` | Stop after N instructions, to catch endless loops |
| `--trust-plugins` | Allow [native plugins](/guide/plugins) |
| `-- WORDS` | Pass words to the game. Read them with `env.args()` |

`rook debug` starts the [line debugger](/guide/debugging#step-through-code).

## Run on a phone or in a browser

```sh
rook run demo --target android --watch
rook run demo --target web -- --lan
```

Options for the platform come after `--`.

| Platform | Option | Effect |
| --- | --- | --- |
| Android | `--device SERIAL` | Choose one of several devices, as listed by `adb devices` |
| Android | `--no-logs` | Return at once instead of showing the output |
| Web | `--port N` | Use another port |
| Web | `--lan` | Let phones in your network open the page |
| Web | `--no-open` | Do not open a browser |

`--release` before `--` runs the release build.

## Test

```sh
rook test demo
rook test demo --filter health
rook test demo --target android
```

| Option | Effect |
| --- | --- |
| `--filter TEXT` | Only tests with this text in their name |
| `--limit N` | Instructions that each test may use. 10 million unless you change it |
| `--target android` or `web` | Run the tests [on a phone or in a browser](/guide/platforms#test-on-the-real-thing) |

## Build

| Command | Result |
| --- | --- |
| `rook build` | Bytecode in `out/NAME.rbc` |
| `rook bundle -o DIR` | A folder with an [executable](/guide/desktop), its libraries and assets |
| `rook bundle -o DIR --loose` | The same, with a folder of assets instead of `game.pak` |
| `rook bundle -o DIR --patch PAK` | The program and [only the changed assets](/guide/desktop#send-only-what-changed) |
| `rook build --native` | Only the executable |
| `rook build --target android` | An [APK](/guide/android) for testing |
| `rook build --target android --release` | An APK signed with your key |
| `rook build --target android --release -o NAME.aab` | A bundle for [Google Play](/guide/android-release) |
| `rook build --target android -- --project DIR` | A project for [Android Studio](/guide/android-java#continue-in-android-studio) |
| `rook build --target web` | A [web page](/guide/web) in `out/web` |

| Option | Effect |
| --- | --- |
| `-o PATH` | Where to write |
| `--native` | Compile with a C compiler, for this computer or with `--target android` |
| `-O2`, `-O3` | Optimization of native code. `-O2` unless you change it |
| `--lto` | Optimize across all parts of a native program |
| `--cpu-native` | Use every feature of your own processor. Not for players |

## Packages

| Command | Result |
| --- | --- |
| `rook search TEXT` | Look in the registry |
| `rook add registry:NAME@VERSION` | Add a package. Also `OWNER/REPOSITORY` or a folder |
| `rook remove NAME` | Remove one |
| `rook list`, `rook tree` | Show direct packages, or all of them |
| `rook update` | Move to newer allowed versions |
| `rook install --frozen` | Fetch exactly what `rook.lock` says |

`--offline` uses only what is already on this computer. `--frozen` refuses to change `rook.lock`. Both work with `check`, `test`, `run`, `build` and `bundle`.

## Shaders

| Command | Result |
| --- | --- |
| `rkslc FILE` | Check a shader |
| `rkslc FILE --reflect` | List its uniforms |
| `rkslc test FILE` | [Run its tests](/guide/shaders-advanced#test-a-shader) on the CPU |
| `rkslc stack A B` | Check whether shaders can be [joined](/guide/shaders-advanced#join-shaders) |
| `rkslc cost FILE` | Count image samples and calculations for each pixel |
| `rkslc bind FILE --assets . -o OUT.rk` | Write a Rook class with [checked names](/guide/shaders-advanced#checked-names) |
| `rkslc --library NAME` | Print the source of a built-in module |

## Environment variables

| Name | Meaning |
| --- | --- |
| `ANDROID_HOME` | Folder of the Android SDK |
| `CASTREL_ANDROID_KEYSTORE`, `CASTREL_ANDROID_KEY_ALIAS`, `CASTREL_ANDROID_KEYSTORE_PASSWORD`, `CASTREL_ANDROID_KEY_PASSWORD` | [Your key](/guide/android-release#create-your-key) for release builds. The last one is only needed when it differs |
| `CASTREL_ANDROID_RUNTIME`, `CASTREL_WEB_RUNTIME` | A runtime that you built yourself |
| `CC`, `CXX` | Compilers for native builds |
| `ROOK_PKG_CACHE` | Where downloaded packages are kept |
| `ROOK_REGISTRY` | Another package list |

A command that fails ends with an exit code other than 0, so build servers notice it.
