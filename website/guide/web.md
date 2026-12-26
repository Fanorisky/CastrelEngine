# Web builds

One command turns a project into a web page that runs in current browsers on computers and phones.

```sh
rook doctor web
rook run demo --target web
rook build demo --target web
```

`doctor` checks that your SDK has the web runtime. `run` starts a local server and opens the game. `build` writes the finished page to `demo/out/web`.

::: tip
If `doctor` reports that the web runtime is missing, [build it once](https://github.com/Fanorisky/CastrelEngine/tree/main/web#build-the-runtime) and set `CASTREL_WEB_RUNTIME` to its folder.
:::

## Try it on a phone

```sh
rook run demo --target web -- --lan
```

Open the printed address on a phone in the same network. Other options after `--` are `--port 9000` and `--no-open`.

## Settings

```json
{
  "name": "demo",
  "entry": "src/main.rook",
  "platforms": {
    "web": { "title": "My Game", "icon": "icon.png" }
  }
}
```

`title` is the name of the browser tab until the game opens its window. `icon` is a PNG in the project folder.

## Publish

Upload everything inside `demo/out/web`.

- **itch.io:** Pack the contents of `demo/out/web` into a ZIP with `index.html` at the top level. Choose **HTML** as the kind of project and tick **This file will be played in the browser**.
- **GitHub Pages:** Commit the folder to the branch that Pages serves.
- **Your own server:** Copy the folder. No special settings are needed.

Keep the `licenses` folder with the game. Opening `index.html` directly from disk does not work.

## What is different in a browser

| Topic | Behavior |
| --- | --- |
| Sound | Starts after the first click, tap or key press |
| Saved data | Stays in the browser for this page address. Clearing site data deletes it |
| Fullscreen | Only after a click or key press. The first tap on a phone switches to it, unless the game is embedded in another page |
| Hidden tab | The game slows to four frames per second |
| Music | Loaded completely before playing. Prefer small Ogg files |
| `quit()` | Ends the game but cannot close the tab |
| Network | `http.get`, `http.send` and `websocket.connect` work. Other sites must allow your page with an `Access-Control-Allow-Origin` header. Browsers do not allow TCP connections, servers, extra headers or a CA file, and a page on `https://` can only open `wss://` addresses |
| Graphics | OpenGL features work through WebGL 2, including shadows and post effects |

Players download all assets before the game starts. Remove unused files, and let `rook.json` [make sounds and images smaller](/guide/desktop#smaller-files). `rook build --target web --release` then shows what takes the space.

## Older browsers

The page contains two versions of the runtime and picks the right one. Older browsers get a slower version. Add `?compat` to the address to test it.

## Faster logic

The page compiles the game to WebAssembly when it opens. You can also do that while building, for example to check the code with other WebAssembly tools. This needs Emscripten and a source checkout of Castrel.

```sh
CASTREL_WEB_MODE=native ./web/build.sh path/to/demo
```

[Plugins](/guide/plugins) also need this script. The [web notes](https://github.com/Fanorisky/CastrelEngine/tree/main/web) describe it in detail.
