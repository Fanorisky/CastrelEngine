<script setup>
import { withBase } from 'vitepress'
const demos = [
  { title: 'Moonkeep', type: '2D platformer', image: 'gameplay.png', anchor: 'moonkeep' },
  { title: 'Castrel Workshop', type: 'UI & particles', image: 'workshop.png', anchor: 'castrel-workshop' },
  { title: 'Cloudstep Observatory', type: '3D rendering', image: 'cloudstep.png', anchor: 'cloudstep-observatory' }
]
const cards = [
  { title: '2D & 3D rendering', text: 'Sprites, tile layers, scene graphs, static glTF and OpenGL effects.', link: '/reference/engine-guide.html#render-a-3d-world', icon: '◇' },
  { title: 'Game systems', text: 'Input maps, UI, audio, assets and fixed-step simulation.', link: '/api/index.html', icon: '▦' },
  { title: 'One language, two paths', text: 'Iterate with CastleVM and build native executables through Rook.', link: '/ecosystem.html', icon: '⌘' }
]
</script>

<template>
  <main class="castrel-home">
    <section class="castrel-hero">
      <div class="hero-copy">
        <div class="eyebrow"><span class="status-dot"></span> Game development SDK</div>
        <h1>Build worlds<br>with <span>Castrel.</span></h1>
        <p>A 2D and 3D game engine for Rook. Create, iterate with hot reload, and ship native games.</p>
        <div class="hero-actions">
          <a class="primary-action" :href="withBase('/guide/quick-start.html')">Get started <span>→</span></a>
          <a class="secondary-action" :href="withBase('/api/index.html')">Explore API</a>
        </div>
      </div>
      <a class="hero-art" :href="withBase('/showcase.html')" aria-label="Explore the Castrel showcase">
        <div class="art-bar"><span class="window-dots"><i></i><i></i><i></i></span><span>Moonkeep / gameplay</span></div>
        <img :src="withBase('/generated/gameplay.png')" alt="Moonkeep platform game against a moonlit castle skyline">
        <div class="art-caption"><span>Castrel showcase</span><span>View demos →</span></div>
      </a>
    </section>
    <section class="home-capabilities">
      <div class="section-heading"><span class="eyebrow">Engine overview</span><h2>Everything starts with a game.</h2></div>
      <div class="cap-grid">
        <a v-for="card in cards" :key="card.title" class="cap-card" :href="withBase(card.link)">
          <span class="cap-icon">{{ card.icon }}</span>
          <h3>{{ card.title }}</h3><p>{{ card.text }}</p><span class="card-arrow">↗</span>
        </a>
      </div>
    </section>
    <section class="home-strip">
      <div class="strip-heading">
        <div><span class="eyebrow">From the showcase</span><h2>Explore real projects</h2></div>
        <a :href="withBase('/showcase.html')">See all demos →</a>
      </div>
      <div class="demo-grid">
        <a v-for="demo in demos" :key="demo.title" class="demo-card" :href="withBase('/showcase.html#' + demo.anchor)">
          <img :src="withBase('/generated/' + demo.image)" :alt="demo.title">
          <div><strong>{{ demo.title }}</strong><span>{{ demo.type }}</span></div>
        </a>
      </div>
    </section>
  </main>
</template>
