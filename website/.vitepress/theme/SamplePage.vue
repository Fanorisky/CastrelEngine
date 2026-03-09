<script setup>
import { computed } from 'vue'
import { withBase } from 'vitepress'
import modules from '../generated/api-index.json'
import { samples } from './games.mjs'
import DemoPlayer from './DemoPlayer.vue'

const props = defineProps({ id: { type: String, required: true } })
const sample = computed(() => samples[props.id])
const links = computed(() => sample.value.modules.map(name => modules.find(m => m.name === name)).filter(Boolean))
</script>

<template>
  <main class="castrel page">
    <nav class="sample-tabs" aria-label="Samples">
      <div class="wrap">
        <a v-for="(item, key) in samples" :key="key" :href="withBase('/samples/' + key + '.html')" :aria-current="key === id ? 'page' : undefined">{{ item.title }}</a>
      </div>
    </nav>
    <div class="wrap sample-body">
      <h1>{{ sample.title }}</h1>
      <p class="lead">{{ sample.text }}</p>
      <div class="code-and-play">
        <div class="code-pane"><slot /></div>
        <div class="sample-side">
          <DemoPlayer :id="id" :key="id" />
          <p>Uses <template v-for="(m, i) in links" :key="m.name"><template v-if="i">, </template><a :href="withBase(m.href)"><code>{{ m.name }}</code></a></template></p>
          <p><a :href="'https://github.com/Fanorisky/CastrelEngine/blob/main/website/samples/' + id + '.rook'">View the file on GitHub</a></p>
        </div>
      </div>
    </div>
  </main>
</template>
