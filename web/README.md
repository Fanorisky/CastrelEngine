# Castrel in the browser

## Build and run a game

A Castrel SDK that includes the web runtime turns a project into a browser game with one
command. It needs no Emscripten, CMake or Node.js.

```sh
rook doctor web
rook run my_game --target web
rook build my_game --target web
```

`run` starts a web server on this computer and opens the game in your browser. `build` writes
`out/web`, or the directory given with `-o`. Upload its contents to any static web host, such
as GitHub Pages or itch.io. Opening `index.html` as a file does not work, because browsers do
not let a page load the game from local files. `--release` makes no difference for the web.

| Option of `run` | Effect |
| --- | --- |
| `-- --port NUMBER` | Use this port. The default is 8000, or the next free one |
| `-- --lan` | Let other devices on your network open the game, for example a phone |
| `-- --no-open` | Do not open a browser |

Both settings in `rook.json` are optional.

```json
{
  "name": "my_game",
  "entry": "src/main.rk",
  "platforms": {
    "web": { "title": "My Game", "icon": "icon.png" }
  }
}
```

`title` is the page title until the game opens its window, which then sets it. It defaults to
the project name. `icon` is a PNG inside the project.

A build holds the runtime, `game.data` with the bytecode and `assets`, and the library notices
in `licenses`, which must stay with the game. Building again replaces these files and keeps
any others in the directory. Games with native plugins still need [`build.sh`](#build-from-source).

## Build the runtime

`tools/web-runtime.sh OUTPUT` builds the runtime once with the tools below. Configure the
desktop build with `-DCASTREL_WEB_RUNTIME=OUTPUT` to install it with the SDK, or set the
environment variable of the same name to use it directly.

## Tools for building from source

- Native `rook` compiler (from a desktop CastrelEngine build) to compile `.rk` projects into `.rbc` bytecode.
- Emscripten SDK (`emcmake`, `emcc`, `em++`) with ports `sdl3`, `libpng`, `libjpeg`, `freetype`, `zlib`, `ogg`, `vorbis`.
  `source tools/emsdk.sh DIRECTORY` installs the tested version.
- `nlohmann/json` headers (e.g. `/usr/include/nlohmann/json.hpp`).
- Node.js, which the Emscripten SDK includes.
- Optional for automated browser verification: Playwright and Chromium.

Initialize dependencies in a Git checkout with
`git submodule update --init --recursive`. The release source package includes
both submodules. By default the browser build uses
`deps/RookLang/deps/CastleVM`, the same revision as the desktop SDK.
For a custom build set `ROOK_BIN` and `CASTLEVM_DIR` to matching versions.

## Build from source

```bash
# Default: builds examples/chess into /tmp/castrel-web-build/dist/
./web/build.sh

# Or build any other Castrel Rook game (e.g., examples/lentera):
./web/build.sh examples/lentera
```

The build runs in `/tmp/castrel-web-build` (override with `BUILD_DIR=...`) and emits a self-contained web bundle in `$BUILD_DIR/dist/`:
- `index.html`
- `index.js` and `index.wasm` for browsers with JavaScript Promise Integration (Chrome 137, Firefox 153, Safari 27, Samsung Internet 30 or newer)
- `index.compat.js` and `index.compat.wasm` for older browsers. They need up to 30% more CPU time. Add `?compat` to the address to test them
- `game.data` (the bytecode and `assets`, unpacked into `/game` by `loader.js`)

### Native mode

`CASTREL_WEB_MODE=native ./web/build.sh GAME` compiles the game's Rook code to WebAssembly while building. By default the runtime compiles the bytecode in the browser instead, which takes a few milliseconds when the page opens. Native mode links the runtime for each game, so it needs Emscripten.

## Page and display

The canvas covers the page and is drawn at the resolution of the screen. Scaling happens in the final copy, so a larger screen does not make a game render more pixels. Set `scaleMode("expand")` to fill the bars on phones. The first tap on a touch screen switches to fullscreen and turns the screen to suit the game, except inside another page's frame. `game.display.safeArea()` leaves out the notch.

A page of your own needs `<canvas id="canvas">` with a CSS size and `Module.canvas` before `index.js` loads. See [shell.html](shell.html).

`Module.setStatus` receives `Downloading... (RECEIVED/TOTAL)` in bytes while the runtime and the game arrive. A build writes the sizes into `index.html` as `castrelSizes`, since hosts that compress files hide them. Pass them on as `Module.castrelSizes = { wasm, data }`. Without them the text is `Downloading... 1.2 MB`.

Frames follow the display, with `targetFPS` as the limit. A hidden tab runs four frames a second.
The scheduler tolerates small clock differences such as 59.94 Hz on a nominal 60 Hz display.
For example, a 60 FPS game on a 90 Hz display can wait one refresh for a frame and two for the next.
When a whole number of fixed updates fits into each scheduled frame, the browser runtime counts
the scheduled frames to decide how many updates to run. A missed frame still triggers catch-up.
`game.debug.frameMillis()` and shaders use the actual elapsed time.

## Saves

Saves are kept in the browser's IndexedDB, with a separate store for each page address. Clearing the site's data removes them. In a private window they last until it closes. `rook run` keeps them as long as it gets the same port.

## Run Locally

```bash
python3 -m http.server 8080 --directory /tmp/castrel-web-build/dist
# Open http://127.0.0.1:8080/
```

## Headless Browser Verification

```bash
node ./web/verify.mjs --dist /tmp/castrel-web-build/dist --screenshot /tmp/castrel-web-build/game.png
```

`verify.mjs` serves the bundle locally, launches headless Chromium with WebGL2 enabled, asserts zero `console.error` / `pageerror` events, checks that the WebGL2 renderer and game loop are actively ticking, reads back WebGL2 framebuffer pixels before and after a real key press, verifies non-blank multi-color rendering and visual response to input, and captures a full-window screenshot. `--compat` tests the build for older browsers and `--phone` an emulated phone screen.

To check the number of updates per draw, build the probe with the SDK under test. Use Chromium
with JSPI support so the test can check both web runtimes. It supplies display timestamps
including a missed frame, a long pause and a sustained 59.94 Hz refresh rate.

```sh
rook build web/pacing --target web -o out/pacing
node web/pacing.mjs out/pacing
```
