<script setup>
import { onBeforeUnmount, onMounted, ref } from 'vue'
import { useData, withBase } from 'vitepress'
import { guide } from '../guide.mjs'

const { page } = useData()
const root = ref(null)
const inside = /^(guide|reference)\//.test(page.value.relativePath)
const docs = ref(inside)
const here = '/' + page.value.relativePath.replace(/(index)?\.md$/, '')
const address = link => withBase(link.endsWith('/') ? link : link + '.html')
let screen

const close = () => document.querySelector('.VPNavBarHamburger')?.click()
// The area beside the panel belongs to the panel's backdrop.
function beside(event) { if (event.target === screen && event.clientX < screen.getBoundingClientRect().left) close() }
function key(event) { if (event.key === 'Escape') close() }
onMounted(() => {
  screen = root.value.closest('.VPNavScreen')
  screen.addEventListener('click', beside)
  document.addEventListener('keydown', key)
})
onBeforeUnmount(() => {
  screen.removeEventListener('click', beside)
  document.removeEventListener('keydown', key)
})
</script>

<template>
  <div ref="root" class="phone-menu" :class="{ docs }">
    <button v-if="inside" type="button" class="phone-back" @click="docs = !docs">{{ docs ? 'Back to main menu' : 'Pages of the docs' }}</button>
    <nav v-if="docs" aria-label="Docs">
      <details v-for="group in guide" :key="group.text" :open="group.items.some(item => item.link === here)">
        <summary>{{ group.text }}</summary>
        <a v-for="item in group.items" :key="item.link" :href="address(item.link)" :aria-current="item.link === here ? 'page' : null" @click="close">{{ item.text }}</a>
      </details>
    </nav>
  </div>
</template>
