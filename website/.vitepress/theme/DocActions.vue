<script setup>
import { computed, ref } from 'vue'
import { useData, withBase } from 'vitepress'
import Icon from './Icon.vue'

const { page } = useData()
const copied = ref(false)
const file = computed(() => page.value.relativePath)
const area = computed(() => file.value.split('/')[0])
const written = computed(() => area.value === 'guide' || area.value === 'reference')
const sources = { 'engine-guide': 'docs/game.md', performance: 'docs/performance.md', sdk: 'SDK.md' }
const source = computed(() => 'https://github.com/Fanorisky/CastrelEngine/edit/main/' +
  (area.value === 'reference' ? sources[file.value.slice(10, -3)] : 'website/' + file.value))
const plain = computed(() => withBase('/' + file.value.replace(/md$/, 'txt')))

async function copy() {
  try { await navigator.clipboard.writeText(location.origin + location.pathname) } catch { return }
  copied.value = true
  setTimeout(() => { copied.value = false }, 2000)
}
</script>

<template>
  <div v-if="written" class="doc-actions">
    <p>This page</p>
    <a :href="source" target="_blank" rel="noreferrer"><Icon name="pencil" />Edit on GitHub</a>
    <a :href="plain" target="_blank"><Icon name="file-text" />View as Markdown</a>
    <button type="button" @click="copy"><Icon :name="copied ? 'check' : 'link'" />{{ copied ? 'Copied' : 'Copy link' }}</button>
  </div>
</template>
