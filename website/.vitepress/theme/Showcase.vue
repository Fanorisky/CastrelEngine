<script setup>
import { withBase } from 'vitepress'
import { games } from './games.mjs'
import Icon from './Icon.vue'
import DemoPlayer from './DemoPlayer.vue'
</script>

<template>
  <main class="castrel page">
    <header class="page-head">
      <div class="wrap section-head">
        <div>
          <h1>Showcase</h1>
          <p>Projects that ship with Castrel. Play them here, or run them from the repository with the Castrel SDK on your PATH.</p>
        </div>
        <a class="button" :href="withBase('/guide/example-games.html')"><Icon name="book-open" />About these games</a>
      </div>
    </header>
    <div class="wrap">
      <section v-for="(game, id) in games" :id="id" :key="id" class="show">
        <DemoPlayer :id="id" />
        <div class="show-copy">
          <h2>{{ game.title }}</h2>
          <p>{{ game.text }}</p>
          <pre tabindex="0"><code>{{ game.run }}</code></pre>
          <div class="actions"><a class="button quiet small" :href="game.source"><Icon name="code" />Read the source</a><a v-if="game.guide" class="button quiet small" :href="withBase(game.guide)"><Icon name="book-open" />How it works</a></div>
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
