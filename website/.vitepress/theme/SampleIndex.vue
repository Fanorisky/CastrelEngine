<script setup>
import { withBase } from 'vitepress'
import Icon from './Icon.vue'
import { sampleGroups, samples } from './games.mjs'

const count = Object.keys(samples).length
const slug = title => title.toLowerCase().replace(/[^a-z0-9]+/g, '-')
</script>

<template>
  <main class="castrel page">
    <header class="page-head">
      <div class="wrap section-head">
        <div>
          <h1>Samples</h1>
          <p>{{ count }} small programs that each show one part of the engine. Read the code and run it on the same page.</p>
        </div>
        <a class="button" :href="withBase('/playground.html')"><Icon name="code" />Open the playground</a>
      </div>
    </header>
    <nav class="sample-tabs" aria-label="Topics">
      <div class="wrap">
        <a v-for="group in sampleGroups" :key="group.title" :href="'#' + slug(group.title)"><Icon :name="group.icon" />{{ group.title }}</a>
      </div>
    </nav>
    <div class="wrap">
      <section v-for="group in sampleGroups" :key="group.title" class="sample-group">
        <h2 :id="slug(group.title)">{{ group.title }}</h2>
        <ul class="sample-grid">
          <li v-for="(sample, id) in group.samples" :key="id">
            <a :href="withBase('/samples/' + id + '.html')">
              <img :src="withBase('/media/sample-' + id + '.webp')" width="640" height="360" alt="" loading="lazy">
              <strong>{{ sample.title }}</strong>
              <span>{{ sample.text }}</span>
            </a>
          </li>
        </ul>
      </section>
      <p class="after">For whole games, see the <a :href="withBase('/showcase.html')">showcase</a>.</p>
    </div>
  </main>
</template>
