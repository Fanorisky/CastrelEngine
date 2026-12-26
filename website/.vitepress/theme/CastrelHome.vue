<script setup>
import { withBase } from 'vitepress'
import linux from 'simple-icons/icons/linux.svg?raw'
import android from 'simple-icons/icons/android.svg?raw'
import web from 'simple-icons/icons/html5.svg?raw'
import modules from '../generated/api-index.json'
import { samples } from './games.mjs'
import GameGrid from './GameGrid.vue'
import DemoPlayer from './DemoPlayer.vue'

const more = Object.keys(samples).length - 1
const taste = ['parallax', 'breakout', 'fog', 'instances', 'model', 'form', 'piano', 'render-target'].map(id => ({ id, ...samples[id] }))
const windows = '<svg viewBox="0 0 24 24"><path d="M2 2h9.4v9.4H2zM12.6 2H22v9.4h-9.4zM2 12.6h9.4V22H2zM12.6 12.6H22V22h-9.4z"/></svg>'
const repo = 'https://github.com/Fanorisky/CastrelEngine'
const targets = [
  { name: 'Linux', icon: linux, text: 'x86_64, native or bytecode', href: withBase('/guide/installation.html') },
  { name: 'Windows', icon: windows, text: 'x86_64, native or bytecode', href: withBase('/guide/installation.html#windows') },
  { name: 'Android', icon: android, text: 'ARM64, ARMv7 and x86_64', href: withBase('/guide/android.html') },
  { name: 'Web', icon: web, text: 'WebAssembly and WebGL2', href: withBase('/guide/web.html') }
]
const phone = [
  ['Play on your phone', 'Connect it with a cable. No Android Studio, no Gradle and no C compiler are needed, and a build takes seconds.', 'rook run demo --target android'],
  ['Change it while you hold it', 'Save a file, and the game on the phone takes the new code, images and shaders without starting again.', 'rook run demo --target android --watch'],
  ['Send it to Google Play', 'One command makes the signed bundle. Ads, purchases and other Java or Kotlin code connect through a small class.', 'rook build demo --target android \\\n  --release -o demo.aab']
]
const claims = [
  ['20,000 sprites, one draw call', 'Move, turn and fade each one as its own node. Castrel sends all that share an image to the graphics card at once.'],
  ['5,000 3D objects, three draw calls', 'That includes their shadows. Copies of a mesh are drawn together without any setup.'],
  ['Your game as machine code', 'Rook compiles your game when it starts on desktop and 64-bit Android, and to WebAssembly in the browser. There is nothing else to install.']
]
const features = [
  ['Edit while it runs', 'Save a file and the running game takes the new code at the next frame.'],
  ['2D and 3D together', 'Tile maps, sprites and UI share a window with glTF models, PBR materials and shadows.'],
  ['Tests on the real device', 'Record input to test a whole level without a display, or run the same tests on a phone and in a browser.'],
  ['Every kind of input', 'Bind keyboard, mouse, gamepad and touch controls to the same named actions. Phones add tilt and vibration.'],
  ['Online', 'Load data over HTTPS, or play in rooms with a server that is written in Rook too.'],
  ['Levels from Tiled and LDtk', 'Load maps from free editors, find paths for enemies, and offer the game in several languages.'],
  ['Sharp when it can be', 'Castrel can lower the resolution of heavy scenes on a slow phone and raise it again on a fast one.'],
  ['Sound with 32 voices', 'Play WAV and OGG through separate music, effects and UI buses.'],
  ['Files that load in the background', 'Images, audio, fonts and models decode on worker threads.'],
  ['Native builds', 'Compile the same source through C11 to an executable that needs nothing else installed.'],
  ['Plugins', 'Add C libraries as packages, such as Box2D for physics or SQLite for data.'],
  ['Free under MIT', 'No fees and no revenue share. The engine, language and runtime are all open source.']
]
const toolkits = [
  { name: 'game', title: '2D, input, sound and UI', items: modules.filter(m => m.name.startsWith('game.')) },
  { name: 'three', title: '3D scenes and rendering', items: modules.filter(m => m.name.startsWith('three.')) }
]
</script>

<template>
  <main class="castrel">
    <section class="hero" :style="{ backgroundImage: `url(${withBase('/castrel-horizon.svg')})` }">
      <div class="wrap">
        <h1 class="lockup"><img :src="withBase('/generated/castrel.svg')" alt="" width="132" height="132">Castrel</h1>
        <p class="hero-line">Make 2D and 3D games in Rook</p>
        <p class="hero-text">Castrel is a free, open source game engine. Change your game while it runs, then build it for desktop, Android and the web.</p>
        <div class="actions">
          <a class="button" :href="withBase('/guide/')">Read the docs</a>
          <a class="button quiet" :href="withBase('/samples/')">Browse the samples</a>
        </div>
      </div>
    </section>

    <section class="games">
      <div class="wrap">
        <GameGrid />
        <p class="note">All of them run in your browser. Click one to play it here.</p>
      </div>
    </section>

    <section class="targets">
      <div class="wrap targets-row">
        <div>
          <h2>One game, four platforms</h2>
          <p>Every build shares the same Rook source and the same runtime.</p>
        </div>
        <ul>
          <li v-for="t in targets" :key="t.name">
            <a :href="t.href"><i aria-hidden="true" v-html="t.icon"></i><strong>{{ t.name }}</strong><span>{{ t.text }}</span></a>
          </li>
        </ul>
      </div>
    </section>

    <section class="band">
      <div class="wrap">
        <h2>On your phone in one command</h2>
        <ol class="steps">
          <li v-for="[name, text, command] in phone" :key="name"><strong>{{ name }}</strong><span>{{ text }}</span><pre tabindex="0"><code>{{ command }}</code></pre></li>
        </ol>
        <p class="note">New to phone games? <a :href="withBase('/guide/phone-game.html')">Build a tilting marble game</a> and follow it all the way to the store.</p>
      </div>
    </section>

    <section class="band tint">
      <div class="wrap">
        <h2>Fast, even when the screen is full</h2>
        <dl class="features claims">
          <div v-for="[name, text] in claims" :key="name"><dt>{{ name }}</dt><dd>{{ text }}</dd></div>
        </dl>
        <p class="note">Moving 20,000 sprite nodes takes 2.9 ms of processor time per frame on a 2.1 GHz Intel Xeon, not counting the graphics driver. A frame at 60 Hz lasts 16.7 ms. Lentera, the first game above, ran at 54 to 60 frames per second on an entry-level phone with a PowerVR GE8320.</p>
      </div>
    </section>

    <section class="band">
      <div class="wrap">
        <h2>A taste of Castrel</h2>
        <p class="lead">This is a complete program. Run it and move the knight, then see <a :href="withBase('/samples/')">{{ more }} more like it</a>.</p>
        <div class="code-and-play">
          <div class="code-pane"><slot /></div>
          <DemoPlayer id="sprites" />
        </div>
        <ul class="sample-grid taste">
          <li v-for="sample in taste" :key="sample.id">
            <a :href="withBase('/samples/' + sample.id + '.html')">
              <img :src="withBase('/media/sample-' + sample.id + '.webp')" width="640" height="360" alt="" loading="lazy">
              <strong>{{ sample.title }}</strong>
              <span>{{ sample.text }}</span>
            </a>
          </li>
        </ul>
      </div>
    </section>

    <section class="band tint">
      <div class="wrap">
        <h2>Shaders you can read</h2>
        <p class="lead">Write them in RKSL, which looks like Rook. One file runs on desktops, phones and in browsers. The compiler finds mistakes before the game starts.</p>
        <div class="code-and-play">
          <div class="code-pane"><slot name="shader" /></div>
          <div class="shader-look">
            <a :href="withBase('/playground.html#waves')"><img :src="withBase('/media/shader-waves.webp')" width="640" height="360" alt="Bands of color that flow into each other" loading="lazy"></a>
            <p>Join shaders that do not know each other, give every object its own values, and test them without a graphics card. Kernels move a hundred thousand sparks at once.</p>
            <div class="actions">
              <a class="button" :href="withBase('/playground.html#waves')">Change it in your browser</a>
              <a class="button quiet" :href="withBase('/guide/shaders.html')">Learn RKSL</a>
            </div>
          </div>
        </div>
      </div>
    </section>

    <section class="band">
      <div class="wrap">
        <h2>What you get</h2>
        <dl class="features">
          <div v-for="[name, text] in features" :key="name"><dt>{{ name }}</dt><dd>{{ text }}</dd></div>
        </dl>
      </div>
    </section>

    <section class="band tint">
      <div class="wrap">
        <h2>The API</h2>
        <p class="lead">Import only the modules your game uses. Each one links to its types and signatures.</p>
        <div class="toolkits">
          <section v-for="kit in toolkits" :key="kit.name">
            <h3><code>{{ kit.name }}</code>{{ kit.title }}</h3>
            <ul>
              <li v-for="m in kit.items" :key="m.name"><a :href="withBase(m.href)">{{ m.name.split('.')[1] }}</a><span>{{ m.summary }}</span></li>
            </ul>
          </section>
        </div>
      </div>
    </section>

    <section class="start" :style="{ backgroundImage: `linear-gradient(90deg, #1b1238e0 45%, #1b123880), url(${withBase('/castrel-horizon.svg')})` }">
      <div class="wrap start-row">
        <div>
          <h2>Start your own game</h2>
          <p>The template gives you a window, a square you can move, and a test. Edit it while it runs.</p>
          <div class="actions">
            <a class="button" :href="withBase('/guide/quick-start.html')">Install Castrel</a>
            <a class="button quiet" :href="repo">View on GitHub</a>
          </div>
        </div>
        <pre tabindex="0"><code>curl -fsSL \
  https://fanorisky.github.io/CastrelEngine/install.sh | sh
rook new demo --game
rook run demo --watch</code></pre>
      </div>
    </section>
  </main>
</template>
