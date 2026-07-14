<script setup>
import { computed, onBeforeUnmount, onMounted, ref } from 'vue'
import { useData, useRouter, withBase } from 'vitepress'
import modules from '../generated/api-index.json'
import { guide } from '../guide.mjs'
import { encode } from './playground.mjs'

const { page } = useData()
const router = useRouter()
const copied = ref(false)
const file = computed(() => page.value.relativePath)
const area = computed(() => file.value.split('/')[0])
const written = computed(() => area.value === 'guide' || area.value === 'reference')
const sources = { 'engine-guide': 'docs/game.md', runner: 'docs/runner.md', performance: 'docs/performance.md', sdk: 'SDK.md' }
const source = computed(() => 'https://github.com/Fanorisky/CastrelEngine/edit/main/' +
  (area.value === 'reference' ? sources[file.value.slice(10, -3)] : 'website/' + file.value))
const plain = computed(() => withBase('/' + file.value.replace(/md$/, 'txt')))
const trail = computed(() => {
  if (area.value === 'api') {
    const link = '/' + file.value.replace(/(index)?\.md$/, '')
    const module = modules.find(module => link !== module.href && link.startsWith(module.href.replace(/\/?$/, '/')))
    return [link === '/api/' ? null : ['API', '/api/'], module && [module.name, module.href]].filter(Boolean)
  }
  const link = '/' + file.value.replace(/(index)?\.md$/, '')
  const group = guide.find(group => group.items.some(item => item.link === link))
  return !written.value || link === '/guide/' ? [] : [['Docs', '/guide/'], group && [group.text, group.items[0].link + (group.items[0].link.endsWith('/') ? '' : '.html')]].filter(Boolean)
})

async function copy() {
  try { await navigator.clipboard.writeText(location.origin + location.pathname) } catch { return }
  copied.value = true
  setTimeout(() => { copied.value = false }, 2000)
}
async function openCode(event) {
  const button = event.target.closest?.('.open-code')
  if (!button) return
  const code = button.parentElement.querySelector('pre.shiki code').innerText.replace(/\n+$/, '') + '\n'
  router.go(withBase('/playground.html') + '#code=' + await encode({ 'main.rook': code }))
}
onMounted(() => document.addEventListener('click', openCode))
onBeforeUnmount(() => document.removeEventListener('click', openCode))
</script>

<template>
  <div v-if="written || trail.length" class="doc-tools">
    <nav v-if="trail.length" aria-label="Location">
      <a v-for="[text, link] in trail" :key="link" :href="withBase(link)">{{ text }}</a>
      <span aria-current="page">{{ page.title }}</span>
    </nav>
    <div v-if="written">
      <button type="button" @click="copy">{{ copied ? 'Copied' : 'Copy link' }}</button>
      <a :href="plain" target="_blank">View as Markdown</a>
      <a :href="source" target="_blank" rel="noreferrer">Edit on GitHub</a>
    </div>
  </div>
</template>
