<script setup>
import { onBeforeUnmount, onMounted, ref } from 'vue'
import { withBase } from 'vitepress'
import linux from 'simple-icons/icons/linux.svg?raw'
import android from 'simple-icons/icons/android.svg?raw'
import web from 'simple-icons/icons/html5.svg?raw'
import { release } from '../guide.mjs'
import { samples } from './games.mjs'
import GameGrid from './GameGrid.vue'
import DemoPlayer from './DemoPlayer.vue'

const root = ref(null)
const grid = ref(null)
const more = Object.keys(samples).length - 1
const taste = ['bricks', 'model', 'form', 'particles'].map(id => ({ id, ...samples[id] }))
const windows = '<svg viewBox="0 0 24 24"><path d="M2 2h9.4v9.4H2zM12.6 2H22v9.4h-9.4zM2 12.6h9.4V22H2zM12.6 12.6H22V22h-9.4z"/></svg>'
const repo = 'https://github.com/Fanorisky/CastrelEngine'
const targets = [
  { name: 'Linux', icon: linux, href: '/guide/installation.html' },
  { name: 'Windows', icon: windows, href: '/guide/installation.html#windows' },
  { name: 'Android', icon: android, href: '/guide/android.html' },
  { name: 'Web', icon: web, href: '/guide/web.html' }
]
const cards = [
  { title: 'Change it while it runs', text: 'Save a file, and the running game takes the new code at the next frame. The score, the level and everything on screen stay. This clip is the Playground.',
    video: 'reload', alt: 'Numbers change in the code and the circles in the running game follow', link: '/playground.html', action: 'Try it in your browser' },
  { title: 'Shaders you can read', text: 'RKSL looks like Rook, and one file runs on desktops, phones and in browsers. Mistakes show up before the game starts.',
    image: 'shader-waves', alt: 'Bands of color that flow into each other', link: '/playground.html#waves', action: 'Edit this shader' },
  { title: 'Thousands at once', text: 'Castrel draws 20,000 sprites that share an image in one call. Moving them takes 2.9 ms per frame on a 2.1 GHz Xeon.',
    image: 'sample-instances', alt: 'A field of many cubes', link: '/guide/performance.html', action: 'See how it works' },
  { title: '3D in the same window', text: 'Load glTF models, light them and add fog, shadows and bloom. 2D menus go on top.',
    image: 'island', alt: '', link: '/guide/3d-start.html', action: 'Make a 3D scene' },
  { title: 'Every kind of input', text: 'Name an action once and bind keys, gamepads and touch to it. Record it all to test whole levels.',
    image: 'platformer', alt: '', link: '/guide/actions.html', action: 'Bind an action' },
  { title: 'Play together', text: 'Write the server in Rook too. Four players share this market, and only what changed is sent.',
    image: 'village', alt: '', link: '/guide/multiplayer.html', action: 'Go online' }
]
let observer

onMounted(() => {
  if (matchMedia('(prefers-reduced-motion: reduce)').matches) return
  observer = new IntersectionObserver(entries => {
    for (const { target, isIntersecting } of entries) {
      if (target.tagName === 'VIDEO') isIntersecting ? target.play().catch(() => {}) : target.pause()
      else if (isIntersecting) {
        target.classList.replace('waiting', 'arrived')
        observer.unobserve(target)
      }
    }
  }, { threshold: 0.1 })
  for (const video of root.value.querySelectorAll('.cards video')) observer.observe(video)
  for (const part of root.value.querySelectorAll('.rise')) {
    if (part.getBoundingClientRect().top < innerHeight) continue
    part.classList.add('waiting')
    observer.observe(part)
  }
})
onBeforeUnmount(() => observer?.disconnect())
</script>

<template>
  <main ref="root" class="castrel">
    <section class="hero" :style="{ backgroundImage: `url(${withBase('/castrel-horizon.svg')})` }">
      <div class="wrap">
        <h1 class="lockup"><img :src="withBase('/generated/castrel.svg')" alt="" width="132" height="132">Castrel</h1>
        <p class="hero-line">Make 2D and 3D games in Rook</p>
        <p class="hero-text">Castrel is a free game engine for people who like to write code. Change your game while it runs, then build it for desktop, Android and the web.</p>
        <div class="actions">
          <button type="button" class="button" @click="grid.show('mercusuar')">Play a game</button>
          <a class="button quiet" :href="withBase('/guide/installation.html')">Install</a>
        </div>
        <p class="hero-version"><a :href="repo + '/blob/main/CHANGELOG.md'">Version {{ release }}</a>, open source under the MIT License</p>
      </div>
    </section>

    <section class="games">
      <div class="wrap">
        <GameGrid ref="grid" />
        <p class="note">All of them run in your browser. Click one to play it here.</p>
      </div>
    </section>

    <section class="devices">
      <div class="wrap">
        <div class="screens rise" role="img" aria-label="The painted valley of Gust in a desktop window and on a phone, where it shows more of the valley">
          <div class="window"><i></i><img :src="withBase('/media/gust-desktop.webp')" width="1120" height="630" alt="" loading="lazy"></div>
          <img class="phone" :src="withBase('/media/gust-phone.webp')" width="844" height="390" alt="" loading="lazy">
        </div>
        <div>
          <h2>One game, every screen</h2>
          <p>Gust is the same Rook source in a window and on a phone. No Android Studio, no Gradle and no C compiler are needed.</p>
          <pre tabindex="0"><code>rook run gust
rook run gust --target android
rook build gust --target web</code></pre>
          <ul>
            <li v-for="t in targets" :key="t.name"><a :href="withBase(t.href)"><i aria-hidden="true" v-html="t.icon"></i>{{ t.name }}</a></li>
          </ul>
        </div>
      </div>
    </section>

    <section class="band">
      <div class="wrap">
        <h2>What it does for you</h2>
        <ul class="cards">
          <li v-for="card in cards" :key="card.title" class="rise">
            <video v-if="card.video" :src="withBase('/media/' + card.video + '.mp4')" :poster="withBase('/media/' + card.video + '.webp')" muted loop playsinline preload="none" :aria-label="card.alt"></video>
            <img v-else :src="withBase('/media/' + card.image + '.webp')" width="640" height="360" :alt="card.alt" loading="lazy">
            <h3>{{ card.title }}</h3>
            <p>{{ card.text }}</p>
            <a :href="withBase(card.link)">{{ card.action }}</a>
          </li>
        </ul>
      </div>
    </section>

    <section class="band tint">
      <div class="wrap">
        <h2>A whole program</h2>
        <p class="lead">Run it and move the knight. <a :href="withBase('/samples/')">{{ more }} more samples</a> show one thing each.</p>
        <div class="code-and-play">
          <div class="code-pane"><slot /></div>
          <DemoPlayer id="sprites" />
        </div>
        <ul class="sample-grid taste">
          <li v-for="sample in taste" :key="sample.id">
            <a :href="withBase('/samples/' + sample.id + '.html')">
              <img :src="withBase('/media/sample-' + sample.id + '.webp')" width="640" height="360" alt="" loading="lazy">
              <strong>{{ sample.title }}</strong>
            </a>
          </li>
        </ul>
      </div>
    </section>

    <section class="start" :style="{ backgroundImage: `linear-gradient(90deg, #1b1238e0 45%, #1b123880), url(${withBase('/castrel-horizon.svg')})` }">
      <div class="wrap start-row">
        <div>
          <h2>Start your own game</h2>
          <p>The template gives you a window, a square you can move, and a test. Edit it while it runs.</p>
          <div class="actions">
            <a class="button" :href="withBase('/guide/quick-start.html')">Quick start</a>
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
