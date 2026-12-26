<script setup>
import { nextTick, onBeforeUnmount, onMounted, ref } from 'vue'
import { withBase } from 'vitepress'
import { games } from './games.mjs'

const front = ['mercusuar', 'bottle', 'lentera', 'nightmarket'].map(id => [id, games[id]])
import DemoPlayer from './DemoPlayer.vue'

const grid = ref(null)
const dialog = ref(null)
const open = ref('')
let observer

async function show(id) {
  open.value = id
  await nextTick()
  dialog.value.showModal()
}

onMounted(() => {
  if (matchMedia('(prefers-reduced-motion: reduce)').matches) return
  observer = new IntersectionObserver(entries => {
    for (const { target, isIntersecting } of entries) {
      if (isIntersecting) target.play().catch(() => {})
      else target.pause()
    }
  }, { threshold: 0.2 })
  grid.value.querySelectorAll('video').forEach(video => observer.observe(video))
})
onBeforeUnmount(() => observer?.disconnect())
</script>

<template>
  <div>
    <ul ref="grid" class="game-grid">
      <li v-for="[id, game] in front" :key="id">
        <button type="button" @click="show(id)">
          <video :poster="withBase('/media/' + id + '.webp')" :src="withBase('/media/' + id + '.mp4')" muted loop playsinline preload="none" :aria-label="game.alt"></video>
          <span class="game-name"><strong>{{ game.title }}</strong><span>{{ game.kind }}</span><b>Play</b></span>
        </button>
      </li>
    </ul>
    <dialog ref="dialog" class="game-dialog" :class="{ tall: open === 'bottle' }" :aria-label="games[open]?.title" @close="open = ''" @click.self="dialog.close()">
      <div v-if="open" class="game-dialog-inner">
        <div class="game-dialog-top">
          <h2>{{ games[open].title }}</h2>
          <a :href="games[open].source">Source</a>
          <button type="button" @click="dialog.close()">Close</button>
        </div>
        <DemoPlayer :id="open" :key="open" autostart />
      </div>
    </dialog>
  </div>
</template>
