<script setup>
import { withBase } from 'vitepress'
import { samples } from './games.mjs'
</script>

<template>
  <main class="castrel page">
    <header class="page-head">
      <div class="wrap">
        <h1>Samples</h1>
        <p>Small programs that each show one part of the engine. Read the code and run it on the same page.</p>
      </div>
    </header>
    <div class="wrap">
      <ul class="sample-grid">
        <li v-for="(sample, id) in samples" :key="id">
          <a :href="withBase('/samples/' + id + '.html')">
            <img :src="withBase('/media/sample-' + id + '.webp')" width="640" height="360" alt="" loading="lazy">
            <strong>{{ sample.title }}</strong>
            <span>{{ sample.text }}</span>
          </a>
        </li>
      </ul>
      <p class="after">For whole games, see the <a :href="withBase('/showcase.html')">showcase</a>.</p>
    </div>
  </main>
</template>
