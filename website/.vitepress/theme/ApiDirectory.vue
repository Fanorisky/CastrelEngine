<script setup>
import { ref, computed } from 'vue'
import { withBase } from 'vitepress'
import modules from '../generated/api-index.json'

const query = ref('')
const filtered = computed(() => {
  const q = query.value.trim().toLowerCase()
  return modules.map(m => {
    const moduleMatch = (m.name + ' ' + m.summary).toLowerCase().includes(q)
    const types = moduleMatch ? m.types : m.types.filter(t =>
      (t.name + ' ' + t.description).toLowerCase().includes(q) ||
      t.members.some(e => (t.name + '.' + e.name).toLowerCase().includes(q)))
    const functions = m.functions.filter(f => f.name.toLowerCase().includes(q))
    return { ...m, types, functions, visible: moduleMatch || types.length > 0 || functions.length > 0 }
  }).filter(m => m.visible)
})
const typeCount = modules.reduce((n, m) => n + m.types.length, 0)
</script>

<template>
  <div class="api-directory">
    <div class="api-directory-bar">
      <label for="api-filter">Filter modules, types and members</label>
      <input id="api-filter" v-model="query" type="search" placeholder="Search, e.g. Sprite or game.input">
      <span>{{ modules.length }} modules · {{ typeCount }} types</span>
    </div>
    <div v-if="!filtered.length" class="api-empty">No matching modules or types.</div>
    <section v-for="m in filtered" :key="m.name" class="api-module-card">
      <div class="api-module-heading">
        <a :href="withBase(m.href)"><code>{{ m.name }}</code></a>
        <span>{{ m.types.length }} types</span>
      </div>
      <p>{{ m.summary }}</p>
      <div class="api-type-grid">
        <a v-for="t in m.types" :key="t.name" :href="withBase(t.href + '.html')">
          <strong>{{ t.name }}</strong><small>{{ t.kind }}</small>
        </a>
      </div>
      <a v-if="m.functions.length" class="api-module-functions" :href="withBase(m.href + '#functions-and-constants')">
        {{ m.functions.length }} functions and constants →
      </a>
    </section>
  </div>
</template>
