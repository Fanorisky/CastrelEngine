# Castrel documentation site

The site uses VitePress and imports the engine guide, walkthrough, performance report and SDK guide from the repository during preparation. Generated pages and media are ignored by Git.

## Local development

Requires Node.js 22 and npm.

```sh
cd website
npm ci
npm run dev
```

Run `npm run build` to validate the production site. The default deployment base is `/CastrelEngine/`. Set `CASTREL_SITE_BASE=/` for a root-domain build.

## Guides

`guide/*.md` has one page per feature, listed in the sidebar in `.vitepress/guide.mjs`. Every `rook` block is a complete program or a file of tests. Mark fragments as `text`. Images and sounds can be any file in `examples/*/assets`. `<LiveSample id="camera" />` embeds a sample.

After a build, run `node scripts/check-docs.mjs` from `website` with Playwright installed. This checks navigation, guide programs and the local frame report viewer in Chromium.

From the repository root, run all blocks or name the pages to check with the engine's `rook`.

```sh
python3 tests/site_guides.py build/rook
python3 tests/site_guides.py build/rook sprites tiles
```

## Demos and samples

`samples/*.rk` are the programs on the Samples pages. An optional shader with the same base name,
such as `samples/passes.rksl`, appears alongside the code on the page and in the playground.
The pack includes the shader as an asset. Titles, help text and touch buttons live in `.vitepress/theme/games.mjs`.

`public/play` holds one browser runtime and a data pack for each game and sample. After changing a sample, a game or the engine, rebuild it with an active Emscripten SDK. The script takes an optional path to another engine checkout.

```sh
ROOK_BIN=/path/to/castrel/bin/rook website/scripts/build-play.sh
```

`public/play/engine-revision.txt` records the engine commit used. `node scripts/check-play.mjs` checks that every demo has its pack and images, and that each pack matches its sample source. `node scripts/check-loading.mjs` watches the loading bar with a slow server and needs Playwright.
`node scripts/check-rendering.mjs` runs Collisions, Sprites, Render Passes and Decals in Chromium
with Playwright and checks their rendering behavior.

## Playground

`playground.md` compiles and runs programs inside the page. `playground/main.cpp` is the Rook and RKSL compiler, which `build-play.sh` builds as `public/play/compiler.wasm` together with the runtime. `public/play/worker.js` runs it, and `public/play/index.html?live` plays the result. Programs can use every asset of the demo packs by name.

The samples are its examples too. Add a program with its own shaders as a folder in `playground/programs`, and list it in `Playground.vue`.

After `npm run build`, this runs all of them in Chromium with Playwright.

```sh
PLAYWRIGHT_PATH=/path/to/node_modules/playwright node scripts/check-playground.mjs
```

## Publish

In the repository settings, open **Pages**, then set **Build and deployment / Source** to **GitHub Actions**. Merge the documentation workflow into `main` or run it manually on `main`. The workflow builds the site and deploys the Pages artifact. Pull requests only build the site.

The default URL is `https://fanorisky.github.io/CastrelEngine/`.
