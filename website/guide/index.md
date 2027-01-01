---
aside: false
---

# Documentation

These pages explain every part of Castrel, from the first window to a finished game on Android or the web. Each one covers a single feature with code that you can copy and run.

<div class="doc-cards">
<section>
<Icon name="rocket" />
<h2 id="start-here">Start here</h2>
<p>From nothing to a small game that you can test.</p>
<ul>
<li><a href="./installation.html">Install Castrel</a></li>
<li><a href="./quick-start.html">Quick start: a moving square</a></li>
<li><a href="./game-loop.html">The game loop</a></li>
<li><a href="./scenes.html">Scenes</a></li>
<li><a href="./language.html">The Rook language for games</a></li>
</ul>
</section>
<section>
<Icon name="image" />
<h2 id="make-a-2d-game">Make a 2D game</h2>
<p>Pictures, levels, movement and light.</p>
<ul>
<li><a href="./drawing.html">Draw shapes</a></li>
<li><a href="./sprites.html">Show and animate sprites</a></li>
<li><a href="./tiles.html">Build levels from tiles</a></li>
<li><a href="./camera.html">Follow the player with a camera</a></li>
<li><a href="./collisions.html">Stop the player at walls</a></li>
<li><a href="./pathfinding.html">Send enemies after the player</a></li>
<li><a href="./lighting-2d.html">Light a dark cave</a></li>
</ul>
</section>
<section>
<Icon name="box" />
<h2 id="make-a-3d-game">Make a 3D game</h2>
<p>Models, materials, lights and cameras.</p>
<ul>
<li><a href="./3d-start.html">Your first 3D scene</a></li>
<li><a href="./models.html">Load a model</a></li>
<li><a href="./materials.html">Choose materials</a></li>
<li><a href="./lights.html">Light the scene</a></li>
<li><a href="./sky.html">Add a sky, fog and shadows</a></li>
<li><a href="./3d-cameras.html">Move the camera</a></li>
</ul>
</section>
<section>
<Icon name="sliders-horizontal" />
<h2 id="add-controls,-menus-and-sound">Add controls, menus and sound</h2>
<p>For keyboard, mouse, touch and gamepad.</p>
<ul>
<li><a href="./actions.html">One action, many devices</a></li>
<li><a href="./touch.html">Touch controls and tilt</a></li>
<li><a href="./ui.html">Build a menu</a></li>
<li><a href="./audio.html">Play sounds and music</a></li>
<li><a href="./save-data.html">Keep a high score</a></li>
<li><a href="./tweens.html">Animate a value or a cutscene</a></li>
<li><a href="./localization.html">Offer several languages</a></li>
</ul>
</section>
<section>
<Icon name="zap" />
<h2 id="go-further">Go further</h2>
<p>Shaders, online play and tests.</p>
<ul>
<li><a href="./shaders.html">Write a shader</a></li>
<li><a href="./shaders-kernels.html">Compute on the graphics card</a></li>
<li><a href="./networking.html">Send a score to a server</a></li>
<li><a href="./multiplayer.html">Play together</a></li>
<li><a href="./testing.html">Test without playing by hand</a></li>
<li><a href="./performance.html">Find out why a game is slow</a></li>
<li><a href="./frame-times.html">Read a frame report</a></li>
</ul>
</section>
<section>
<Icon name="package" />
<h2 id="publish">Publish</h2>
<p>One project for every platform.</p>
<ul>
<li><a href="./phone-game.html">From an idea to Google Play</a></li>
<li><a href="./desktop.html">Linux and Windows</a></li>
<li><a href="./web.html">The web</a></li>
<li><a href="./android.html">Android</a></li>
<li><a href="./android-release.html">Release on Google Play</a></li>
<li><a href="./android-java.html">Show ads or sell things</a></li>
<li><a href="./checklist.html">Release checklist</a></li>
</ul>
</section>
</div>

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

- The canvas is scaled up to the window, so edges look blocky when it is small. [Sharp drawing](/guide/window#sharp-or-pixelated) avoids that, but only with a graphics card.
- 3D models cannot use Draco compression.
- [Shaders](/guide/shaders) are written in RKSL. GLSL and HLSL files are not supported.
- There is no built-in physics engine. [Collisions](/guide/collisions) covers boxes and tiles, and the [Box2D plugin](/guide/plugins) adds rigid bodies.
- Build scenes and levels in code or load them from your own files. [CASIDE](/guide/frame-times#run-a-game-in-caside) lets you edit code and inspect a running game side by side.
- iOS is not supported.

The [roadmap](https://github.com/Fanorisky/CastrelEngine/blob/main/ROADMAP.md) shows what is planned.
