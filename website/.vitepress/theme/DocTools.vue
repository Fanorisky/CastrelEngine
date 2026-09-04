<script setup>
import { computed, onBeforeUnmount, onMounted } from 'vue'
import { useData, useRouter, withBase } from 'vitepress'
import modules from '../generated/api-index.json'
import { guide } from '../guide.mjs'
import DocActions from './DocActions.vue'
import Icon from './Icon.vue'
import { encode } from './playground.mjs'

const { page, frontmatter } = useData()
const router = useRouter()
const file = computed(() => page.value.relativePath)
const area = computed(() => file.value.split('/')[0])
const written = computed(() => area.value === 'guide' || area.value === 'reference')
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
      <a class="home" :href="withBase('/')" aria-label="Home"><Icon name="house" /></a>
      <template v-for="[text, link] in trail" :key="link"><Icon name="chevron-right" /><a :href="withBase(link)">{{ text }}</a></template>
      <Icon name="chevron-right" />
      <span aria-current="page">{{ page.title }}</span>
    </nav>
    <DocActions :class="{ beside: frontmatter.aside !== false }" />
  </div>
</template>
