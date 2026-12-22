<script setup>
import { withBase } from 'vitepress'

const demos = [
  { title: 'Moonkeep', type: '2D platformer', image: 'gameplay.png', anchor: 'moonkeep' },
  { title: 'Castrel Workshop', type: 'UI & particles', image: 'workshop.png', anchor: 'castrel-workshop' }
]
</script>

<template>
  <main class="castrel-home">
    <section class="brand-banner" aria-labelledby="brand-title">
      <div class="brand-lockup">
        <img :src="withBase('/generated/castrel.svg')" alt="" class="brand-mark">
        <div>
          <h1 id="brand-title">Castrel</h1>
          <p>Game Engine</p>
        </div>
      </div>
    </section>

    <section class="intro-band">
      <div class="home-inner intro-layout">
        <div>
          <h2>A game engine built around Rook.</h2>
          <p>Build 2D and 3D games with a focused gameplay API, live code reload, and a native compilation path.</p>
        </div>
        <div class="intro-actions">
          <a class="home-button" :href="withBase('/guide/quick-start.html')">Get started <span aria-hidden="true">→</span></a>
          <a class="text-link" :href="withBase('/api/index.html')">Explore the API <span aria-hidden="true">↗</span></a>
        </div>
      </div>
    </section>

    <section class="feature-band">
      <div class="home-inner">
        <div class="section-top">
          <div><p class="section-label">Engine showcase</p><h2>From scene to screen</h2></div>
          <a class="section-link" :href="withBase('/showcase.html')">All showcases <span aria-hidden="true">→</span></a>
        </div>
        <a class="featured-demo" :href="withBase('/showcase.html#cloudstep-observatory')">
          <div class="featured-image">
            <img :src="withBase('/generated/cloudstep.png')" alt="Cloudstep Observatory rendered with lighting and a floating 3D scene">
          </div>
          <div class="featured-copy">
            <p class="section-label">3D rendering</p>
            <h3>Cloudstep Observatory</h3>
            <p>Explore a static glTF scene with PBR materials, lights and OpenGL post-processing.</p>
            <span class="feature-link">Explore the demo →</span>
          </div>
        </a>
        <div class="demo-pair">
          <a v-for="demo in demos" :key="demo.title" class="demo-tile" :href="withBase('/showcase.html#' + demo.anchor)">
            <img :src="withBase('/generated/' + demo.image)" :alt="demo.title + ' screenshot'" loading="lazy">
            <div><h3>{{ demo.title }}</h3><span>{{ demo.type }} →</span></div>
          </a>
        </div>
      </div>
    </section>

    <section class="toolkit-band">
      <div class="home-inner">
        <p class="section-label">The toolkit</p>
        <h2>Explore the engine</h2>
        <div class="toolkit-links">
          <a :href="withBase('/reference/engine-guide.html')"><strong>Engine guide</strong><span>Scenes, input, rendering and assets →</span></a>
          <a :href="withBase('/api/index.html')"><strong>API reference</strong><span>Browse the gameplay modules →</span></a>
          <a :href="withBase('/ecosystem.html')"><strong>Rook &amp; CastleVM</strong><span>Language, runtime and native builds →</span></a>
        </div>
      </div>
    </section>
  </main>
</template>
