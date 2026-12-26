# Documentation

These pages explain every part of Castrel, from the first window to a finished game on Android or the web. Each one covers a single feature with code that you can copy and run.

## Where to begin

1. [Install Castrel](/guide/installation) and check that `rook` works.
2. Follow the [quick start](/guide/quick-start) to open a window and move a square.
3. Build [your first game](/guide/first-game) from an empty file to a tested result.
4. Read [the game loop](/guide/game-loop) and [scenes](/guide/scenes). Most other pages build on them.

Making a game for phones? [From an idea to Google Play](/guide/phone-game) builds a tilting marble game with tests, icon and release.

New to Rook? [Rook for game code](/guide/language) covers the part of the language that games use.

## Find a feature

| I want to | Read |
| --- | --- |
| Draw shapes and images | [Drawing](/guide/drawing), [sprites](/guide/sprites) |
| Fill a level with tiles | [Tile maps](/guide/tiles), [Tiled and LDtk](/guide/level-editors) |
| Follow the player with a camera | [2D camera](/guide/camera) |
| Stop the player at walls | [Collisions](/guide/collisions) |
| Send enemies after the player | [Pathfinding](/guide/pathfinding) |
| Light a dark cave | [Light and shadow in 2D](/guide/lighting-2d) |
| Write a shader | [Shaders](/guide/shaders), [kernels](/guide/shaders-kernels) |
| Read keys, a mouse or a gamepad | [Keyboard and mouse](/guide/keyboard-mouse), [actions and gamepads](/guide/actions) |
| Add touch controls or tilt | [Touch](/guide/touch) |
| Build a menu | [User interface](/guide/ui) |
| Play sounds and music | [Sound and music](/guide/audio) |
| Keep a high score | [Save data](/guide/save-data) |
| Send a score to a server | [Networking](/guide/networking) |
| Play together | [Multiplayer](/guide/multiplayer) |
| Offer several languages | [Several languages](/guide/localization) |
| Animate a value or a cutscene | [Tweens and timelines](/guide/tweens) |
| Show a 3D model | [Your first 3D scene](/guide/3d-start), [meshes and models](/guide/models) |
| Light a 3D scene | [Lights](/guide/lights), [sky, fog and shadows](/guide/sky) |
| Test without playing by hand | [Tests and replays](/guide/testing) |
| Publish the game | [Desktop](/guide/desktop), [web](/guide/web), [Android](/guide/android), [Google Play](/guide/android-release) |
| Show ads or sell things | [Java and Kotlin](/guide/android-java) |

## Look something up

- [Recipes](/guide/recipes) are short programs for common needs, such as a good jump, slow motion or waves of enemies.
- [Commands](/guide/commands) lists every command and option, and [rook.json](/guide/manifest) every setting.
- [Questions and answers](/guide/faq) covers cost, platforms and speed.
- [How Castrel works](/guide/how-it-works) shows what happens between your source and the screen.

## Other ways to learn

- The [samples](/samples/) are small programs that run on the page next to their code.
- The [example games](/guide/example-games) show how the parts fit together in a whole project.
- The [API reference](/api/) lists every public type, field and method.
- The [engine guide](/reference/engine-guide) holds the engine's reference notes on one page.

## What Castrel does not do yet

Knowing the limits early can save you a rewrite.

- 3D models are static. Skeletal animation, morph targets and Draco compression are not supported.
- [Shaders](/guide/shaders) are written in RKSL. GLSL and HLSL files are not supported.
- There is no built-in physics engine. [Collisions](/guide/collisions) covers boxes and tiles, and the [Box2D plugin](/guide/plugins) adds rigid bodies.
- There is no visual editor. Scenes and levels are made in code or loaded from your own files.
- iOS is not supported.
