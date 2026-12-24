# Castrel Engine Web / WASM (Emscripten + WebGL2)

This directory contains the Emscripten WebAssembly build, HTML5 WebGL2 shell, and headless Chromium verification harness for running compiled RookLang bytecode (`.rbc`) games on CastleVM + CastrelEngine in a browser.

## Prerequisites

- Native `rook` compiler (from a desktop CastrelEngine build) to compile `.rook` projects into `.rbc` bytecode.
- Emscripten SDK (`emcmake`, `emcc`, `em++`) with ports `sdl3`, `libpng`, `libjpeg`, `freetype`, `zlib`, `ogg`, `vorbis`.
- `nlohmann/json` headers (e.g. `/usr/include/nlohmann/json.hpp`).
- Optional for automated browser verification: Node.js + Playwright + Chromium.

Initialize dependencies in a Git checkout with
`git submodule update --init --recursive`. The release source package includes
both submodules. By default the browser build uses
`deps/RookLang/deps/CastleVM`, the same revision as the desktop SDK.
For a custom build set `ROOK_BIN` and `CASTLEVM_DIR` to matching versions.

## Build a Castrel Game for Web

```bash
# Default: builds examples/moonkeep into /tmp/castrel-web-build/dist/
./web/build.sh

# Or build any other Castrel Rook game (e.g., examples/citadel.rook, examples/relay, examples/workshop):
./web/build.sh examples/citadel.rook
```

The build runs in `/tmp/castrel-web-build` (override with `BUILD_DIR=...`) and emits a self-contained web bundle in `$BUILD_DIR/dist/`:
- `index.html`
- `index.js`
- `index.wasm`
- `index.data` (preloaded `/game/game.rbc` + `/game/assets`)

## Saves

Saves are kept in the browser's IndexedDB, with a separate store for each page address. Clearing the site's data removes them. In a private window they last until it closes.

## Run Locally

```bash
python3 -m http.server 8080 --directory /tmp/castrel-web-build/dist
# Open http://127.0.0.1:8080/
```

## Headless Browser Verification

```bash
node ./web/verify.mjs --dist /tmp/castrel-web-build/dist --screenshot /tmp/castrel-web-build/moonkeep.png
```

`verify.mjs` serves the bundle locally, launches headless Chromium with WebGL2 enabled, asserts zero `console.error` / `pageerror` events, checks that the WebGL2 renderer and game loop are actively ticking, reads back WebGL2 framebuffer pixels before and after real keyboard input (`Enter`, `ArrowRight`, `Space`), verifies non-blank multi-color rendering and visual response to input, and captures a full-window screenshot.
