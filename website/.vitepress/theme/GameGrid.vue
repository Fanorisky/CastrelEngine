<script setup>
import { nextTick, onBeforeUnmount, onMounted, ref } from 'vue'
import { withBase } from 'vitepress'
import { games } from './games.mjs'

import DemoPlayer from './DemoPlayer.vue'
import Icon from './Icon.vue'

const props = defineProps({ ids: { type: Array, required: true } })
const front = props.ids.map(id => [id, games[id]])
const elsewhere = ref(false)

const grid = ref(null)
const dialog = ref(null)
const open = ref('')
let observer
const seen = new Set()

// Videos behind the dialog would take time from the game.
function playVideos() {
  for (const video of seen) {
    if (open.value || elsewhere.value) video.pause()
    else video.play().catch(() => {})
  }
}

// The other grids of the page pause too.
const tell = busy => window.dispatchEvent(new CustomEvent('castrel-dialog', { detail: { busy, from: props.ids } }))
function hear({ detail }) {
  if (detail.from === props.ids) return
  elsewhere.value = detail.busy
  playVideos()
}
function closed() {
  open.value = ''
  tell(false)
  playVideos()
}

async function show(id) {
  open.value = id
  tell(true)
  playVideos()
  await nextTick()
  dialog.value.showModal()
}

defineExpose({ show })
onMounted(() => {
  window.addEventListener('castrel-dialog', hear)
  const early = window.castrelClick
  if (early?.isConnected && early.dataset.game && props.ids.includes(early.dataset.game)) {
    window.castrelClick = null
    show(early.dataset.game)
  }
  if (matchMedia('(prefers-reduced-motion: reduce)').matches) return
  observer = new IntersectionObserver(entries => {
    for (const { target, isIntersecting } of entries) {
      if (isIntersecting) seen.add(target)
      else {
        seen.delete(target)
        target.pause()
      }
    }
    playVideos()
  }, { threshold: 0.2 })
  grid.value.querySelectorAll('video').forEach(video => observer.observe(video))
})
onBeforeUnmount(() => {
  window.removeEventListener('castrel-dialog', hear)
  observer?.disconnect()
})
</script>

<template>
  <div>
    <ul ref="grid" class="game-grid">
      <li v-for="[id, game] in front" :key="id">
        <button type="button" :data-game="id" @click="show(id)">
          <video :poster="withBase('/media/' + id + '.webp')" :src="withBase('/media/' + id + '.mp4')" muted loop playsinline preload="none" :aria-label="game.alt"></video>
          <span class="game-name"><strong>{{ game.title }}</strong><span>{{ game.kind }}</span><b><Icon name="play" />Play</b></span>
        </button>
      </li>
    </ul>
    <dialog ref="dialog" class="game-dialog" :aria-label="games[open]?.title" @close="closed" @click.self="dialog.close()">
      <div v-if="open" class="game-dialog-inner">
        <div class="game-dialog-top">
          <h2>{{ games[open].title }}</h2>
          <a :href="games[open].source"><Icon name="code" />Source</a>
          <button type="button" @click="dialog.close()"><Icon name="x" />Close</button>
        </div>
        <DemoPlayer :id="open" :key="open" autostart />
      </div>
    </dialog>
  </div>
</template>
