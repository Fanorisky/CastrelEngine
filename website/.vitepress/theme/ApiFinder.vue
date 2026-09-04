<script setup>
import { ref, computed, onMounted, onBeforeUnmount, nextTick } from 'vue'
import { withBase } from 'vitepress'
import Icon from './Icon.vue'
import modules from '../generated/api-index.json'

const dialog = ref(null)
const input = ref(null)
const query = ref('')
const entries = modules.flatMap(m => [
  { name: m.name, context: 'Module', href: m.href },
  ...m.types.flatMap(t => [
    { name: t.name, context: m.name + ' · ' + t.kind, href: t.href + '.html' },
    ...t.members.map(e => ({
      name: e.name, context: m.name + '.' + t.name + ' · ' + e.kind,
      href: t.href + '.html#' + e.anchor
    }))
  ]),
  ...m.functions.map(f => ({ name: f.name, context: m.name + ' · ' + f.kind, href: m.href + '#' + f.anchor }))
])
const results = computed(() => {
  const q = query.value.trim().toLowerCase()
  if (!q) return entries.filter(e => e.context === 'Module').slice(0, 20)
  const words = q.split(/\s+/)
  return entries.filter(e => {
    const text = (e.context.split(' · ')[0] + '.' + e.name + ' ' + e.context).toLowerCase()
    return words.every(word => text.includes(word))
  })
    .sort((a, b) => Number(b.name.toLowerCase().startsWith(q)) - Number(a.name.toLowerCase().startsWith(q)))
    .slice(0, 50)
})
async function open() {
  query.value = ''
  if (!dialog.value?.open) dialog.value?.showModal()
  await nextTick()
  input.value?.focus()
}
function close() { dialog.value?.close() }
function keydown(e) {
  if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'p') {
    e.preventDefault()
    open()
  }
}
onMounted(() => window.addEventListener('keydown', keydown))
onBeforeUnmount(() => window.removeEventListener('keydown', keydown))
</script>

<template>
  <button class="api-finder-button" type="button" @click="open"><Icon name="search" />API search <kbd>Ctrl P</kbd></button>
  <dialog ref="dialog" class="api-finder-dialog" @click.self="close">
    <div class="api-finder-inner">
      <div class="api-finder-top">
        <input ref="input" v-model="query" type="search" aria-label="Search API" placeholder="Search modules, types and functions">
        <button type="button" @click="close">Esc</button>
      </div>
      <div class="api-finder-results">
        <p v-if="!results.length">No results found.</p>
        <a v-for="(entry, i) in results" :key="i" :href="withBase(entry.href)" @click="close">
          <strong>{{ entry.name }}</strong><small>{{ entry.context }}</small>
        </a>
      </div>
    </div>
  </dialog>
</template>
