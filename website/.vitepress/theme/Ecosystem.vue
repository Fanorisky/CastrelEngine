<script setup>
import { withBase } from 'vitepress'
import Icon from './Icon.vue'

const github = 'https://github.com/Fanorisky/'
const parts = [
  { icon: 'gamepad-2', title: 'Castrel Engine', text: 'The game layer: drawing, input, sound, assets, interfaces and scenes, on desktops, Android and the web.',
    links: [['Engine guide', '/reference/engine-guide.html'], ['API reference', '/api/'], ['Repository', github + 'CastrelEngine']] },
  { icon: 'code', title: 'Rook', text: 'The language. It brings the compiler, the test runner, the package manager and the support for your editor.',
    links: [['Rook website', 'https://fanorisky.github.io/RookLang/'], ['Rook for game code', '/guide/language.html'], ['Repository', github + 'RookLang']] },
  { icon: 'server', title: 'CastleVM', text: 'The runtime. It checks and runs the compiled program, and turns busy functions into machine code.',
    links: [['Runtime reference', github + 'CastleVM/blob/main/docs/runtime.md'], ['How Castrel works', '/guide/how-it-works.html'], ['Repository', github + 'CastleVM']] },
  { icon: 'package', title: 'Packages', text: 'Rook code that games share: maps, pathfinding, online rooms, translations and more.',
    links: [['Packages for games', '/guide/packages.html'], ['Package list', 'https://fanorisky.github.io/RookLang/packages.html'], ['Plugins', '/guide/plugins.html']] }
]
const steps = [
  { title: 'Create', text: 'A project with a window, a square and a test.', code: 'rook new demo --game' },
  { title: 'Change', text: 'The running game takes each file you save.', code: 'rook run demo --watch' },
  { title: 'Test', text: 'Tests and replays run without a screen.', code: 'rook test demo' },
  { title: 'Ship', text: 'A native program for people without the SDK.', code: 'rook bundle demo -o dist/demo' }
]
const address = link => link.startsWith('/') ? withBase(link) : link
</script>

<template>
  <main class="castrel page">
    <header class="page-head">
      <div class="wrap section-head">
        <div>
          <h1>Ecosystem</h1>
          <p>Castrel is a game engine, a language and a runtime that are made for each other.</p>
        </div>
        <a class="button" :href="withBase('/guide/quick-start.html')">Quick start<Icon name="arrow-right" /></a>
      </div>
    </header>
    <div class="wrap">
      <ul class="link-cards">
        <li v-for="part in parts" :key="part.title">
          <Icon :name="part.icon" />
          <h2>{{ part.title }}</h2>
          <p>{{ part.text }}</p>
          <a v-for="[text, link] in part.links" :key="text" :href="address(link)">{{ text }}<Icon :name="link.startsWith('/') ? 'arrow-right' : 'arrow-up-right'" /></a>
        </li>
      </ul>
      <h2 class="steps-title">From an idea to a release</h2>
      <ol class="step-row">
        <li v-for="step in steps" :key="step.title">
          <h3>{{ step.title }}</h3>
          <p>{{ step.text }}</p>
          <pre tabindex="0"><code>{{ step.code }}</code></pre>
        </li>
      </ol>
    </div>
  </main>
</template>
