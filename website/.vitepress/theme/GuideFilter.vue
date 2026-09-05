<script setup>
import { computed, nextTick, ref, watch } from 'vue'
import { useRoute, withBase } from 'vitepress'
import { guide } from '../guide.mjs'
import Icon from './Icon.vue'

const query = ref('')
const route = useRoute()
const found = computed(() => {
  const words = query.value.toLowerCase().split(/\s+/).filter(Boolean)
  if (!words.length) return []
  return guide.flatMap(group => group.items.map(item => ({ ...item, group: group.text })))
    .filter(item => words.every(word => (item.group + ' ' + item.text).toLowerCase().includes(word)))
})
const address = link => withBase(link.endsWith('/') ? link : link + '.html')
// Only the group of the current page stays open.
watch(() => route.path, async () => {
  query.value = ''
  await nextTick()
  for (const group of document.querySelectorAll('.VPSidebar .level-0.collapsible:not(.collapsed, .has-active)')) group.querySelector('.caret')?.click()
})
</script>

<template>
  <div class="guide-filter" :class="{ filtering: query.trim() }">
    <Icon name="search" />
    <input v-model="query" type="search" placeholder="Filter pages" aria-label="Filter pages" @keydown.esc="query = ''">
    <ul v-if="query.trim()">
      <li v-for="item in found" :key="item.link"><a :href="address(item.link)">{{ item.text }}<small>{{ item.group }}</small></a></li>
      <li v-if="!found.length" role="status">No page has this name. Press Ctrl+K to search the text of all pages.</li>
    </ul>
  </div>
</template>
