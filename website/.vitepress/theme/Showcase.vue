<script setup>
import { withBase } from 'vitepress'
import { games } from './games.mjs'
import DemoPlayer from './DemoPlayer.vue'
</script>

<template>
  <main class="castrel page">
    <header class="page-head">
      <div class="wrap">
        <h1>Showcase</h1>
        <p>Five projects that ship with Castrel. Play them here, or run them from the repository with the Castrel SDK on your PATH.</p>
      </div>
    </header>
    <div class="wrap">
      <section v-for="(game, id) in games" :id="id" :key="id" class="show">
        <DemoPlayer :id="id" />
        <div class="show-copy">
          <h2>{{ game.title }}</h2>
          <p>{{ game.text }}</p>
          <pre tabindex="0"><code>{{ game.run }}</code></pre>
          <p class="show-links"><a :href="game.source">Read the source</a><a v-if="game.guide" :href="withBase(game.guide)">Follow the walkthrough</a></p>
        </div>
      </section>
      <section class="show-extra">
        <h2>Pinfall</h2>
        <p>Drop marbles into a board of pegs. Pinfall uses the Box2D and SQLite plugins, so it runs from the SDK and not on this page. <a href="https://github.com/Fanorisky/CastrelEngine/blob/main/docs/plugins.md">Read how it works</a>.</p>
        <pre tabindex="0"><code>rook run examples/physics --offline --frozen --trust-plugins</code></pre>
      </section>
    </div>
  </main>
</template>
