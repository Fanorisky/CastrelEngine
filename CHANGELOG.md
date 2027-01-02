# Changelog

## Unreleased

- Added Chess, a game for two players on one screen with complete rules. It also runs on the website.
- `gfx.smoothUI(true)` also gives icons and other small paths the fine edges of letters.
- Added a guide and a live sample that compare `gfx.sharp`, `gfx.antialias` and `uiSharpness`.
- An APK can carry the Rook compiler with `"compiler": true` under `platforms.android`. An editor in it can check, run and debug projects on the phone.
- The Android permission `WRITE_EXTERNAL_STORAGE` also reaches the shared files of Android 10.
- Things that follow the mouse or a finger no longer stop for a frame and jump in the next one when the device reports about as often as the screen refreshes. Clicks still count at their exact position.
- A display that is slightly faster or slower than it says no longer costs a frame every few seconds. The game then follows the display, up to three percent off its own rate.
- The API reference explains the functions of `game`, `game.input` and `game.ui`. The guide shows custom pointers, popups and everything a control can override.
- Reading assets from a pack checks them several times faster. The format stays the same.
- Buttons and other controls of `game.ui` react to a finger when it goes up, so sliding away cancels the press. The mouse still clicks at once.
- `game.embed` works on Android, including shared textures. The fingers on the picture arrive in the game.

## 0.6.0

- Both game loops request VSync by default. Castrel checks the swap interval, uses a timer when needed and resets missed deadlines after a stall.
- F3 and recorded reports show frame percentiles, allocations, GC pauses, heap sweeping, buffer swaps and editor readbacks with the JIT running.
- `GameConfig.gcBudgetMicros` gives the heap 250 µs per frame for sweeping. Set it to zero to skip this work. Tracing live objects can still pause a frame.
- Games can opt into `skipHiddenDraws` to keep updating without drawing when an editor stops requesting pictures.
- Reuse particle settings, gradients and scene ordering, and allocate fewer temporary objects in grid layouts.
- Apps and scenes can draw controls in `drawUI()` at a separate resolution. Set `GameConfig.uiSharpness` to `ui.NATIVE`, `ui.AUTO` or a density limit. Existing games keep their canvas resolution.
- Added pixel alignment, optional smooth UI curves, `quality.Adaptive.updateWorld()` and an opaque panel cache.
- Fonts reuse recent text layouts. Static control trees can opt into `Root.cacheLayout` and invalidate layout after edits.
- Editors can limit the size and rate of game pictures with `game.embed.Host.preview()`. On compatible Linux EGL drivers the two processes share textures. Set `CASTREL_SHARED_TEXTURES=0` to use pixel copies.
- New projects and examples use `.rk`. Existing `.rook` files still work. When both names exist in one folder, imports prefer `.rk`.
- A node that changes parents during an update no longer runs twice in the same step. This applies to both 2D and 3D.
- Changing the array from `Node2D.treeOrder()` leaves the children attached.
- Rays starting inside a capsule hit the surface on the way out. Empty boxes no longer collide with tiles or other boxes.
- `Pointer2D.forget` clears the target's hover and drag state. A tween can replace its sequence from a callback without skipping the first new tween.
- Fixed the OpenGL build with Clang 19 and the browser compiler build with Rook 0.5.

## 0.5.0

### Interfaces

- `game.ui` has lists that only make controls for the rows on the screen, trees, tables with columns that sort,
  split views, context menus, switches, radio buttons, number fields, a color picker, short notes and labels with
  colors and links. The larger ones are in `game.ui.data` and `game.ui.widgets`, next to
  `darkTheme()` and `lightTheme()`.
- `game.ui.windows` has windows that move, resize and fold, message boxes, menu bars, tab views, accordions and side
  bars. `game.ui.forms` has forms with checks, calendars, ranges, tags and property grids. `game.ui.play` has
  meters, cooldowns, radial menus, key binding, hints that follow the device, and dialogue.
- Controls can be dragged and dropped with a mouse, finger, keyboard or gamepad. They show when they are pressed,
  and `theme.touchSize` lets taps close to a small control count.
- Controls can turn, scale, fade and move without changing the layout. `game.ui.skin` draws pictures with fixed
  edges, gradients, borders and shadows behind them.
- Lists scroll sideways, bounce and snap to pages. `root.fill()` keeps an interface clear of notches, `stackBelow`
  turns rows into columns, and menus and dropdowns can float above everything else.
- Controls have smallest and largest sizes, a share of the room and an alignment. Rows can wrap, and labels
  break lines at the width they get.
- `ui.TextArea` holds several lines, and text fields can undo and redo.
- Pages and windows start beside a notch, and side bars and shades continue below it.
- While a mouse button or finger is held, only what it first touched is hovered, and a finger that went up hovers nothing.
- `game.pointing` lets objects of any shape react to hovering, clicks and dragging.
- The right button of the mouse opens context menus. It was the middle one before.
- `examples/skins` is a game screen with three looks that only differ in their style sheet.
- `examples/panels` 1.2 checks interface files while compiling, with the line and column of a mistake, and gives every
  ID a typed name. A page shows the data of the program: `{game.health}`, `bind`, `if`, `each` and templates with
  typed parameters. The compiler checks the code in the file. Style sheets have states such as `:hover` and `:press`,
  nested rules, variables, mixins, arithmetic, `@media`, transitions, `@keyframes` and filters. F12 shows which rules
  hold while the game runs with `--watch` and a tree of the page, and the compiler warns about rules that fit no
  element.

### Code editor and text input

- `game.ui.code` has an editor for code. A change in a file with thousands of lines only costs as much as the lines it
  touches. It colors Rook, RKSL and JSON, indents, pairs brackets, finds and replaces, and marks mistakes. On phones it
  has handles for the selection and keys for symbols. `examples/editor` shows it.
- The code editor knows more keys: copying, cutting, moving, repeating and deleting lines, new lines above and below,
  deleting words, selecting lines and the next match, and scrolling. Text fields move by words and delete them, too.
  Ctrl+Tab no longer moves the code, and Enter of the number pad works.
- The suggestions of the code editor show ten names, scroll, and mark the letters that were typed. A suggestion can have
  a sign for its kind, a note beside the list and a place for the cursor. `CodeArea.accepted` tells which one was taken.
- `code.fit()` finds typed letters in a name, as `drt` in `drawText`.
- `CodeArea.suggestionArea()` gives the box of the suggestions, so that other hints can stay beside it.
- The code editor colors `.ui` and `.style` files, and levels and tables in JSON.
- `TextInput.secret` shows dots for a password and keeps it out of the clipboard.
- `input.startTextInput()` and `TextInput.keyboard` choose the keyboard of a phone, for code, numbers, mail or passwords.
- Text fields show the unfinished words of input methods for Chinese, Japanese and Korean, and
  `input.cursorShape()` changes the pointer.
- Text fields keep the order of deleting and typing, so corrections of on-screen keyboards arrive complete. Games with
  their own fields read `input.typedParts()`.
- `display.keyboardArea()` tells how much of the canvas the keyboard of Android covers, and `display.keyboardPan(false)`
  keeps the picture still while it is open.
- `display.safeArea()` no longer leaves room for the hidden system bars of Android, only for the camera.

### 2D graphics

- `gfx.sharp()` draws shapes, fonts and 3D with the pixels of the screen, while the game keeps its canvas
  size and coordinates. `gfx.antialias()` smooths the edges. Both are also fields of `GameConfig`. Games
  that use neither look the same as before.
- New shapes in `game.graphics`: `ellipse`, `pie`, `arc`, `ring`, `outline` and `lines`. A `Path` has
  curves and holes. `fillWith` and `strokeWith` paint with gradients and repeated images.
- New blend modes: `SCREEN`, `ERASE`, `LIGHTEN`, `DARKEN` and `SUBTRACT`, with both renderers.
- `game.filters` gives objects and groups a blur, a glow, a shadow, an outline, ripples or other colors, and
  filters can be combined. `gfx.mask()` limits drawing to any shape.
- `particles.Effect2D` has gradients, animation frames, rotation, five shapes to start from, and recipes in
  JSON files that reload while the game runs. `Trail2D` draws a ribbon behind something that moves.
- `game.richtext` puts several colors, fonts, images and links into one paragraph.
- `text.scalable()` loads a font that stays sharp at every size and can have an outline. `text.bitmap()`
  loads fonts in the BMFont format.
- Fonts have `spacing`, `lineSpacing` and a `shadow`. `text.Typewriter` shows a text letter by letter.
- `Node2D` has `treeOpacity`, `treeColor` and `treeBlend`, which its children inherit. `drawLayer` and
  `sortByY` choose what covers what.
- `Camera2D` can turn, and `viewport()` shows it in a part of the canvas, for split screens and small maps.
- `graphics.scaleMode("window")` gives the canvas the size of the window, and `graphics.windowZoom()` makes everything
  in it larger or smaller, with letters on whole pixels of the screen. `display.rest()` lets tools wait for input while nothing moves.
- `graphics.view()` shows a whole picture at another place and size, with everything that it clips.
- Sprite clips can give each frame its own time, and regions can say where they were in a larger picture.
- `texture()` reads `.aseprite` files, with every frame and all visible layers.
- The software renderer puts pictures at part pixels on the same pixel as OpenGL.

### 3D graphics

- A scene can have 256 lights instead of 16. `AreaLight3D` is a panel of light, such as a window or a sign.
- Lamps and spotlights cast shadows with `castsShadow`, so they no longer shine through walls.
- `farShadows()` keeps the shadows of the sun sharp near the camera and lets them reach far.
- `Environment.surround()` lights a scene with a panorama, and metal shows what is around it. Panoramas can
  be HDR files, which keep how bright lamps and windows are. `reflect()` does the same with any sky.
- `mirror()` lets smooth surfaces show other objects, and `darkCorners()` darkens corners and gaps.
- `Environment.highRange()` draws a scene with a high dynamic range and one of four tone curves, and
  `glow()` lets bright places shine. Scenes without them look the same as before.
- `Sky3D.textureFilter` keeps textures calm in the distance and sharp at low angles.
- Materials can leave out faces, change the depth test, draw in a given order, and use a stencil.
- `mesh.Builder` makes meshes from vertices of the game and changes them in every frame.
- `three.lines` draws lines, boxes, circles, grids and arrows inside a scene.
- `three.outline` draws a line around an object, also through walls.
- `three.decals` puts marks on the surfaces of other objects.
- `three.level` joins objects that never move, makes the parts of a large level around the camera, and leaves
  out what other objects hide.
- `Particles3D` lets the graphics card move thousands of particles, and `Trail3D` leaves a ribbon in 3D.
- `three.ray` finds the 3D object under the pointer and what a ray hits, down to the triangle. `Picker`
  reports hovering and clicks, and `pushOut()` keeps a player outside of walls and floors.
- `camera.Viewer` is an orbit camera for players, with smooth zoom, panning, limits and touch.
- `World.drawPass()` draws the colors, directions, depth or materials of a world as plain data.

### Animated models

- Animated glTF models. `animation.Rig` gives each copy of a model its own pose, and `animation.Player`
  plays its clips and fades between them. Skins, bones and moving nodes work with both renderers.
- The graphics card moves the vertices of animated models, so a crowd hardly takes processor time.
- Models can have shape keys, for example for faces. Clips move them, and so does `rig.setShape()`.
- `animation.Blend` mixes clips by speed or direction, in step with each other. `playOver()` plays a clip only for
  some bones, `mark()` reports moments such as steps, `turnBone()` lets a head follow something, and `learn()`
  uses the clips of another model.
- `animation.Swing` moves hair, tails and capes like springs.
- Models list their parts and materials, hide parts, load from memory with `loadBytes()`, and can show
  their textures without smoothing.
- `examples/spritebake` turns the animations of a 3D model into a pixel art sheet.

### Assets and sound

- `compress` in `rook.json` turns pictures into compressed textures while a release is built. They take a
  quarter of the graphics memory or less, also inside GLB models. Android and the web get the format of
  phones, and bundles that of desktops.
- `assets.stepTextures()` shows small versions of compressed textures at once and sends the rest over the next
  frames. `assets.limitTextures()` leaves out large versions on weak devices.
- `debug.textureMemory()` counts the bytes of all pictures on the graphics card.
- `RenderTarget.pixels()` and `clear()`, and the new module `game.image`, which turns pixels into PNG
  files and textures and back.
- Sounds can have a place, a low-pass filter and reverb. Buses of your own can limit their voices, have a
  priority, and lower other buses. `three.sound` carries sounds with 3D objects.
- `assets.mount()` lets tools read the assets of another folder. The package `panels` has `Preview`, `Draft` and changes
  of rules for editors, which leave everything else in a file as it was written.
- A file that another program is still writing is read again once it is complete, instead of reporting an
  error during `rook run --watch`.

### Windows and input

- `input.cursorImage()` turns part of an image into the mouse cursor.
- `game.drop` gives the files that a player drops on the window.
- `display.setTitle()` changes the title of the window.
- `input.modifier("ctrl")` also sees shortcuts whose keys are up again before the next frame. Text fields and the
  code editor use it. `input.typedParts(true)` keeps Enter in its place between the letters of one frame, and modifiers of sticky keys count.
- Windows on scaled Wayland displays are drawn with all pixels of the screen, so they are no longer enlarged and blurred.

### Debugging and embedding

- F3 or a tap with four fingers opens a monitor over every game under `rook run` and in APKs for testing. It shows how long
  the game, the engine and the graphics card work on a frame, and which of them limits the frame rate. Its button records
  ten seconds and writes a report to send to someone. `CASTREL_DEBUG_REPORT=FILE` records a whole run.
- `game.debug` has `frameTimes()`, `measure()`, `count()`, `mark()`, `record()`, `report()`, `device()`, `memory()` and
  `monitor()`, and `view()` shows the triangles, the overdraw or the draw calls of a picture.
- `rook debug` stops where a game fails, shows what its objects hold, and lets an editor drive it. Finished games take
  words on the command line without `--`. A game under such an editor goes on while the editor has the focus.
- Lines that a game prints under `rook run` reach other programs in every frame instead of at the end.
- Games under `rook run --watch` no longer stand still while changed code is compiled.
- `game.embed` shows another game inside a program, as sharp and even as in a window of its own. The game stays a
  process of its own, takes mouse, keyboard and gamepads from its host, and can be paused and moved on by single
  frames. `repeated()` tells how often a picture was not ready.
- A program that shows a game with `game.embed` can `watch()` it, read its `timings()` and let it `record()` a report.
- `shader.problems()` finds what is wrong in every function of a shader without drawing it, and the package `panels`
  has `mistakes()` for pages and styles. Both are for editors.

### Performance and platforms

- Native games only contain the functions they use, so they build faster and get smaller.
- Games with `vsync` count the pictures of the display for their steps, so that small delays no longer cause frames with
  no step or two.
- Built-in controls outside of the visible part of a list are not drawn.
- A single picture with color filters is drawn at once instead of on a layer of its own, so a page full of them is
  several times faster.
- Release web builds avoid waiting for WebGL error checks when a mesh builder uploads geometry during play.
- Browser games keep fixed updates in step with the frame limit on displays such as 90 Hz and 144 Hz.
  Adaptive quality accounts for short and long refresh intervals that average out over a full window.
- The Windows SDK is built with the UCRT64 environment of MSYS2, since MINGW64 is going away. `rook bundle` needs its
  terminal and compiler too.
- `rook doctor android` finds the Android SDK of the Arch Linux and Debian packages.
- Fixed: additive and multiplying rectangles on the software renderer with the SDL of the release packages.

### Rook

- Update to [Rook 0.5](https://github.com/Fanorisky/RookLang/blob/main/CHANGELOG.md), with the packages
  `sheets`, `csv` and `pixelkit`.

## 0.4.0

- Update to [Rook 0.4](https://github.com/Fanorisky/RookLang/blob/main/CHANGELOG.md), with
  which libraries write code for your types and files.
- Edit game data in CastleDB. The `cdb` package turns a `.cdb` file into structs, enums and constants
  while the game compiles. `examples/bestiary` shows it, with changes that reach the running game.
- The `sync` package sends only what changed in a struct.
- `assets.textFile()` reads a text file again when it changes during `rook run --watch`.
- Drag a `ui.ScrollView` with a finger or the mouse. A swipe over its buttons scrolls and presses none.
- Clearer names for input: `"pointer"` is a click or the first finger, `"mouse.left"`, `"mouse.middle"`
  and `"mouse.right"` are the buttons, `"key.w"` is a place on the keyboard in every layout, and
  `"shift"`, `"ctrl"` and `"alt"` are either side. All older names keep working.
- `rook check` and editors warn about key names that do not exist, as in `down("spcae")`, and suggest
  the nearest one.
- `input.heldFor()` and `InputMap.heldFor()` tell how long something has been pressed.
- Gamepads keep their number when another one is unplugged. `input.gamepadConnected()` tells whether
  a number is in use.
- Music and other sound wait while the window has no focus, if `pauseOnBlur` is on.
- Esc closes an open `ui.Dialog` or `ui.Dropdown` without quitting the game. Back on Android closes a
  dialog too.
- `game.ui`: held keys repeat, text fields copy and paste, lists show a scroll bar, all gamepads and
  their left sticks move the focus, `Label.wrap` breaks lines, and `Button.held` reports long presses.
- The Playground has a new editor. It completes names, explains them, marks mistakes while you type and
  folds code. Changed Rook code reaches the running game, which goes on from the same place. Your
  programs are kept in a list and can be downloaded as a project.
- A 3D node with a scale of zero draws nothing. It used to stop the game.
- The terminal names files that `preload` could not read, and a damaged save is copied before the game
  replaces it.
- Slow scrolling with a touchpad or a precise wheel counts. Small steps used to be lost.
- `debug.tune("gravity", 900, 0, 2000)` gives a number a slider while the game runs. F1 or a tap with
  three fingers opens the panel, which copies changed values as code. `debug.command` adds commands
  to type. Released games ignore both.
- `rook run --target android` no longer says that the game was closed when a slow phone misses one
  question about it.
- Lentera has values to tune.
- `"assets": { "ogg": true, "png": true }` in `rook.json` stores sounds as Ogg Vorbis and compresses
  pictures without loss in releases. File names stay the same, and `keep` lists exceptions.
- Releases end with a report of the largest assets and of assets that no code names.
- `rook bundle` puts the assets into one file, `game.pak`. `--loose` keeps the folder, which games
  that open assets with `fs.readText` need. `--patch old/game.pak` writes only what changed.
- Games on Android read assets inside the package and no longer copy them at every start.
- `game.tables` reads lists of items, enemies or levels from JSON into structs. `rook check` finds
  wrong types, double ids, unknown fields and references to missing rows, with their line in the
  JSON file. With `--watch`, a changed table reaches the running game.
- `rook check`, `build`, `bundle` and `test` report names of images, sounds, fonts, models, shaders
  and other files that do not exist in `assets`, with the line and the nearest name. `rook run`
  only warns. This also catches names that differ in upper and lower case.
- The loading bar of games in browsers shows how much has arrived, also when the host compresses files.
- Games in browsers draw the screen once, not twice, which makes them faster on phones.
- Gust is a new painted 2D example game: draw the wind and carry a seed across a dry valley.
- Mercusuar is a new 3D example game: guide ships through a storm with the lamp of a lighthouse.
- Swarm circles the pointer in color and draws light trails in browsers.
- The website has new guides for phone games, Google Play, Java and Kotlin, networking,
  multiplayer, languages, level editors, pathfinding and 2D light, plus recipes and references
  for all commands and `rook.json`. Lentera and Swarm run in the browser.
- Ask where a game runs with `system.platform()`, `system.mobile()` and `system.languages()`, and
  what the player holds with `input.lastDevice()`.
- `system.openUrl()` shows a web page, and `input.rumble()` shakes a gamepad.
- `quality.Adaptive` keeps heavy games smooth by choosing how sharply they draw.
- `gfx.restored()` tells when render targets must be drawn again after a device lost its graphics.
- `rook test --target android` and `--target web` run tests on a phone and in a browser.
- Games that use `game.motion` no longer hang at times when they close on Android.
- `rook bundle` copies the shared libraries that a player may not have.
- Compile Android games and native plugins with only the NDK. `rook build --target android`
  accepts `--native` and `--trust-plugins`.
- Change a game while it runs on a phone with `rook run --target android --watch`.
- Connect Android games to Java and Kotlin with `game.android` and `CastrelBridge`. Java builds
  without Gradle. Kotlin and Android libraries use a generated Gradle project that needs no NDK,
  and `-- --project DIR` writes it out. Replays bring messages with `message=BRIDGE:TEXT`.
- Build a signed bundle for Google Play with `rook build --target android --release -o game.aab`.
  `iconBackground` and `meta` in `rook.json` set an adaptive icon and manifest entries.
- HTTPS and `wss` work on Windows and Android without a certificate file, and `http.get` and
  `http.send` work in web builds.
- The downloads include the Android runtime, so `rook build --target android` needs only a JDK
  and Google's Android tools. `rook doctor android` prints one command that installs what is
  missing.
- Read how a player tilts and shakes a phone with `game.motion`.
- Read a render target in a shader or draw it like any texture with `RenderTarget.image()`.
- Tile maps cost less on phone GPUs: each pixel reads one texture instead of dividing integers
  and reading two.
- 2D shaders use medium precision for colors, and phones no longer store depth that a 2D game
  does not use.
- With vsync on, the display alone paces a game whose frame rate matches it. The extra timer
  could make frames miss their refresh.

## 0.3.0

- Install Castrel on Linux and Windows with one command, and keep it current with
  `rook upgrade`. It checks the SHA-256 checksum of every download and can go back with
  `--version`. Once a day, `rook` looks for a new version and mentions it.
  `rook upgrade --notify off` turns that off.
- Download a ready SDK for Windows, with its libraries and the web runtime.
- Update to [Rook 0.3](https://github.com/Fanorisky/RookLang/blob/main/CHANGELOG.md), which
  lists programs that need a change.
- Run games with the JIT compiler of CastleVM on x86-64 (Linux and Windows) and ARM64
  (Linux and Android). `--debug`, `--profile` and `--limit` use the interpreter.
- Compile games to WebAssembly when the page opens. `rook build --target web` needs no
  other tools for it.
- Draw thousands of sprites with `sprites.SpriteBatch` and copies of a mesh with
  `three.MeshBatch3D`. One call draws all of them.
- Spend less processor time on sprites, scene nodes, tile layers and `text`. The
  [performance reports](docs/performance.md) list the time of common scenes.
- Read the numeric arrays of a game in C++ with `rook::elements<T>(value)`.

## 0.2.1 (part of 0.3.0)

- Add custom shaders in RKSL, the Rook Shading Language. One `.rksl` file draws
  sprites, changes 3D materials or filters the whole screen on OpenGL, OpenGL ES
  and WebGL. `game.shader` checks names and types of uniforms, and `three.material`
  takes a shader with `shade`. A failed hot reload keeps the last working shader.
- Join shaders with `shader.stack`. Each one continues with the result of the one
  before, and all run as one program. Screen shaders that read neighbor pixels get
  their own pass automatically. Shaders that would hide earlier results are refused.
- Share RKSL code with modules and `import`. The modules `noise`, `color`, `sdf` and
  `easing` are built in, and hot reload follows imported files.
- Select shader variants with `option`, and give each sprite or 3D object its own
  values with `instance` without extra draws. RKSL also has structs, arrays, cube
  images, sampler parameters, `engine.time`, `engine.delta` and `engine.canvas`.
- Calculate on the GPU with an RKSL `kernel`. It changes every element of a
  `shader.Buffer`, and `drawMany` draws thousands of copies from it in one call, in 2D
  and 3D. This needs no compute shaders, so it also works in browsers and with OpenGL
  3.3 and ES 3.0.
- Use OpenGL 4.3 or ES 3.1 compute shaders after `shader.enableCompute()`. Kernels
  with workgroups write buffers and images, with `barrier()` and atomic functions.
  `rkslc test` runs them on the CPU and finds invocations that race for one element.
- Hand `shared` values from one shader of a stack to the next, and read single
  components of an image with `Channel`, `Channel2` and `Channel3`.
- Add the `rkslc` compiler to the SDK. `rook build` compiles shaders for web and
  Android games and stops when one has an error. `rkslc test` runs the `test` blocks
  of a shader on the CPU, `cost` counts its samples, `stack` checks a combination, and
  `bind` writes a Rook class with checked names for each shader.
- Connect to WebSocket servers from browser games with `websocket.connect`.
- Let the page run while a browser game waits with `await` outside its game loop.
- Read text files with `assets.readText`, and replace all cells of a `TileLayer`
  with `load`.
- Add the packages `tilemaps`, `grid`, `locale` and `netplay`.
- Use Rook 0.2.3 with hash maps, sets, sorting, and modules for text, math, dates,
  encoding and digests.

## 0.2.0 (part of 0.3.0)

- Draw Android games on the GPU with OpenGL ES 3, including shadows, material maps
  and post effects. They used the software renderer before. Images and meshes come
  back when Android discards the graphics of a game in the background.
- Draw tile maps in a shader. Each visible layer is one quad, and only changed tile
  numbers are uploaded. Particles now move and draw in the engine instead of in
  Rook. Large maps and particle effects need a fraction of the CPU time.
- Run games on the faster GPU of Windows laptops that have two.
- Run browser games with roughly half the CPU time per frame or less. The runtime uses
  native WebAssembly exceptions and stack switching, merges draw calls and never
  waits for the GPU. Older browsers get a compatible build automatically.
- Pace browser frames with the display's own clock, which removes stutter, and
  fill phone screens at their real resolution. The first tap goes fullscreen.
- Compile a game's code to WebAssembly with `CASTREL_WEB_MODE=native`.
- Smooth the picture when a window is smaller than the canvas.
- Build browser games with `rook build --target web` and play them with
  `rook run --target web`. The release SDK includes a prebuilt runtime, so games
  need no Emscripten. Set the page title and icon under `platforms.web` in
  `rook.json`. `web/build.sh` now writes `game.data` instead of `index.data`.
- Build Android games with `rook build --target android` and run them on a phone
  with `rook run --target android`. The SDK can include a prebuilt runtime, so
  bytecode games need no NDK, Gradle or vcpkg. `rook doctor android` checks the
  tools. Set the app ID, label, icon, orientation, permissions and version under
  `platforms.android` in `rook.json`. Release builds use your own signing key.
- Add `game.display` with run-time fullscreen switching and the safe area of
  displays with a notch.
- Add `setWindowSize`, `windowWidth`, `windowHeight`, `vsync`, `setVsync` and
  `screenshot` to `game.display`.
- Add `game.system` with clipboard text and phone vibration. Android games need
  the `VIBRATE` permission in `rook.json`.
- Add `game.save.directory`, the folder of a game's saves on each platform.
- Keep saves in browsers after the page closes. They were lost on every reload.
- Save games on Windows when the user folder has letters outside the system code
  page, such as `C:\Users\José`.
- Load sounds and music on Windows from folders and files with such letters.
- Add the `"expand"` scale mode, which grows the canvas to fill a window of any
  shape.
- Draw UI text at whole pixels. Labels inside buttons, tabs and text fields could
  lose a row of pixels.
- Stop `Emitter3D` from failing when a particle shrinks almost to zero.
- Add `game.touch` with up to ten simultaneous touches, press and release edges,
  logical coordinates and `touchN=x,y` replay tokens.
- Add on-screen buttons and sticks in `game.touchpad`. Bind them to actions with
  `InputMap.bindSource` and `bindAxisSource`.
- Deliver typed text in live windows. Add `startTextInput`, `stopTextInput`,
  `textInputActive` and `textInputArea`. Focused `ui.TextInput` controls open the
  on-screen keyboard; `ui.Root.dispose()` closes it.
- Report the Android Back button as the `"back"` key after `trapBack(true)`.
- Android no longer turns a two-finger touch into the Space key. Games that used
  it can read `game.touch` or bind a `VirtualButton`.
- Keep the canvas aspect ratio in windows and displays of another shape. The
  default changed from stretching to `fit`, with centered black bars. Call
  `game.graphics.scaleMode("stretch")` to restore the old behavior or use
  `"integer"` for whole multiples. Pointer positions over the bars fall outside
  the canvas.
- Scale the software canvas on the GPU on Android. The CPU path remains as a
  fallback when SDL cannot create a renderer.
- Show fatal runtime errors with their Rook trace in a dialog on Android and send
  `stdout` and `stderr` to logcat under the `Castrel` tag.
- Remove staged Android assets that are no longer in the package. Saves are kept.
- Support `CASTREL_GRADLE_TASK=bundleRelease` in `android/build.sh` and prefer the
  pinned NDK over the newest installed one.
- Build the desktop SDK on Windows with MinGW-w64. `rook host-target` reports
  `x86_64-windows-gnu`.
- Count text-input carets and `select` ranges in Unicode scalar values. `maxBytes`
  still limits the encoded UTF-8 length.
- Add the [Pinfall native plugin demo](docs/plugins.md) and the public
  `castrel.frame` v1 capability for fixed updates. Include the matching plugin
  SDK, frame adapter and locked native package inputs in the distribution.
- Link native plugins into Android and Web builds. Android supports both RBC
  assets and generated C11 with ARM64, ARMv7 NEON and x86_64 toolchains.
- Prefer one-shot effects when a new sound needs one of 32 busy mixer voices.
  Music and loops are only replaced when every voice holds one.
- Decode audio on Android with libvorbisfile and a built-in WAV reader instead of the
  statically linked LGPL libsndfile. Ogg Vorbis files now load on Android. ADPCM, A-law
  and u-law WAV files no longer do. Set `CASTREL_AUDIO_DECODER=vorbisfile` to use the
  same decoder on the desktop.
- Reload changed asset files under `rook run --watch`. A file that fails to load
  keeps the last good asset and is tried once per version.
- Use Rook 0.2 and CastleVM RBC 7 from recursive Git submodules on desktop,
  Web and Android. Complete source packages include the registry and Git bundle.
- Keep the asset API compatible with the new `async` keyword.
- Exercise OpenGL through EGL on CI and check GitHub private reporting before releases.
- Include public constructors in the API reference and support qualified searches.
- Reset held input and frame timing through SDL lifecycle callbacks. Restore the
  Android presentation surface on resume and test it on an emulator.

## 0.1.1

Version 0.1.1 expands Castrel's Rook game API across input, lifecycle, 2D, UI, audio, assets, persistence, 3D scenes, and post-processing. The same game scripts run in the Rook runner, CastleVM, and native bundles.

### Game API

- Add input action maps for keyboard, mouse, and gamepad buttons and axes, with analog dead zones, edge events, Unicode text entry, relative cursor control, and deterministic input replay.
- Add fixed-step simulation, configurable presentation rate, window resize and focus lifecycle, pause and resume callbacks, and scene stacks with fade transitions.
- Add hierarchical 2D nodes, local and global transforms, named atlas regions, nine-slice sprites, animation clips, visible tile layers, orthogonal autotiling, and camera follow, zoom, and shake.
- Add color- and alpha-aware drawing, nested affine transforms, clipping, blend modes, rounded rectangles, thick lines, polygons, rotated and flipped sprites, and tinting.
- Add tween sequences and timelines, easing, typed signals, cancellable coroutine tasks, cooldowns, timers, state machines, reusable pools, and bounded 2D particle emitters.
- Add themed UI, row, column and grid layouts, scroll views, menus, modal dialogs, tabs, dropdowns, text input with UTF-8 caret movement and selection, and keyboard and gamepad focus navigation.
- Add stereo sound and streamed music, 32 mixer voices, playback control, four audio buses, fades, panning, pitch adjustment, WAV and OGG decoding, and deterministic headless audio state.
- Add FreeType text measurement, wrapping, kerning and glyph atlases, typed asynchronous asset tickets with main-thread publication, reference counts, reload, and JSON save data and preferences with atomic file replacement.

### 3D and rendering

- Add quaternion and matrix math, hierarchical 3D nodes and worlds, perspective and orthographic cameras, cube, plane, sphere, cylinder, cone and torus meshes, and colored point and spot lights.
- Import static glTF 2.0 and GLB scenes with node hierarchies, indexed primitives, PBR materials, external and embedded textures, alpha modes, and unlit materials. Animated, skinned and morph-target models are outside this release.
- Extend the OpenGL renderer with PBR material maps, transparent materials, wireframe, and up to 16 local lights. Software rendering previews static model geometry, base textures, lighting, and fog. GPU shadow maps, advanced PBR texture channels, and post-processing require OpenGL.
- Add reusable OpenGL render targets, bloom, FXAA, vignette, color grading, 3D billboards, particle emitters, and renderer diagnostics.
- Keep existing source, RBC 4 bytecode, native builds, indexed meshes, instancing, and headless replay workflows available.

### Examples and verification

- Test Rook, bytecode, and optimized and checked native builds across the software and OpenGL renderers.
- Reduce the software 3D rasterizer's per-pixel edge work while preserving exact baseline PNG output. Measure native and VM game replays against identical seeded frame inputs.
- Upload changed font glyph regions instead of the full atlas on every text edit.
- Reuse CastleVM frame storage for nested game calls.
- Preserve upstream source pins and include the DejaVu font license with the demos that ship the font.

## 0.1.0

Castrel Engine provides a Linux game SDK with a Rook compiler, a game-enabled CastleVM, and a native build toolchain.

### Engine

- Run a fixed-step game loop with scenes, keyboard and mouse input, and frame-boundary code reloads.
- Draw 2D primitives, bitmap text, sprites, animated PNG atlases, and tile maps.
- Render flat-shaded meshes with an orbit camera, near-plane clipping, and a software depth buffer.
- Play WAV files and synthesized tones through a 16-voice mixer.
- Connect typed signals and schedule delayed or repeating actions with cooperative coroutines.

### Tools and examples

- Create a game with `rook new demo --game`, test it in isolation, and package a native executable with assets.
- Replay recorded input without a display and export the final canvas as a PNG.
- Render a scene from a [C++ application](examples/host) using the installed CMake packages.
