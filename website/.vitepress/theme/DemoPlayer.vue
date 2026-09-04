<script setup>
import { computed, nextTick, onBeforeUnmount, onMounted, ref } from 'vue'
import { withBase } from 'vitepress'
import Icon from './Icon.vue'
import { games, samples } from './games.mjs'

const props = defineProps({ id: { type: String, required: true }, autostart: Boolean })
const demo = computed(() => games[props.id] || samples[props.id])
const poster = computed(() => withBase('/media/' + (samples[props.id] ? 'sample-' : '') + props.id + '.webp'))
const playing = ref(false)
const run = ref(0)
const canExpand = ref(false)
const player = ref(null)
const frame = ref(null)

async function play() {
  window.dispatchEvent(new CustomEvent('castrel-play', { detail: player.value }))
  playing.value = true
  run.value++
  await nextTick()
  frame.value?.focus()
}
function yieldTo(event) {
  if (event.detail !== player.value) playing.value = false
}
function key(code, down) {
  frame.value?.contentWindow?.castrelKey?.(code, down)
}
async function expand() {
  if (document.fullscreenElement) return document.exitFullscreen()
  try {
    await player.value.requestFullscreen()
    const [width, height] = (demo.value.ratio || '16 / 9').split('/').map(Number)
    await screen.orientation.lock(width < height ? 'portrait' : 'landscape')
  } catch {}
  frame.value?.focus()
}

onMounted(() => {
  canExpand.value = !!document.fullscreenEnabled
  window.addEventListener('castrel-play', yieldTo)
  const early = player.value.contains(window.castrelClick)
  if (early) window.castrelClick = null
  if (props.autostart || early) play()
})
onBeforeUnmount(() => window.removeEventListener('castrel-play', yieldTo))
</script>

<template>
  <div ref="player" class="player">
    <div class="player-screen" :style="{ aspectRatio: demo.ratio || '16 / 9' }">
      <iframe
        v-if="playing" ref="frame" :key="run"
        :src="withBase('/play/index.html') + '?game=' + id"
        :title="demo.title" allow="autoplay; fullscreen; gamepad; accelerometer; gyroscope"
      ></iframe>
      <button v-else type="button" class="player-start" tabindex="-1" aria-hidden="true" @click="play">
        <img :src="poster" alt="">
      </button>
    </div>
    <div v-if="playing && demo.keys.length" class="player-keys">
      <button
        v-for="[code, label, name] in demo.keys" :key="code" type="button" :aria-label="name"
        @pointerdown.prevent="$event.currentTarget.setPointerCapture($event.pointerId); key(code, true)"
        @pointerup="key(code, false)" @pointercancel="key(code, false)" @contextmenu.prevent
      >{{ label }}</button>
    </div>
    <div class="player-bar">
      <p>{{ demo.help }}</p>
      <template v-if="playing">
        <button type="button" @click="play"><Icon name="rotate-ccw" />Restart</button>
        <button v-if="canExpand" type="button" @click="expand"><Icon name="maximize" />Full screen</button>
      </template>
      <button v-else type="button" class="player-run" :aria-label="'Run ' + demo.title" @click="play"><Icon name="play" />Run</button>
    </div>
  </div>
</template>
