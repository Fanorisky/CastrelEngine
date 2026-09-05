<script setup>
import { computed, onBeforeUnmount, onMounted, ref } from 'vue'
import { useData } from 'vitepress'
import Icon from './Icon.vue'

const { page } = useData()
const written = computed(() => /^(guide|reference|api)\//.test(page.value.relativePath))
const shown = ref(false)
const lift = ref(0)

function update() {
  shown.value = scrollY > innerHeight
  const footer = document.querySelector('.site-footer')
  lift.value = footer ? Math.max(0, innerHeight - footer.getBoundingClientRect().top) : 0
}
function up() { scrollTo({ top: 0, behavior: matchMedia('(prefers-reduced-motion: reduce)').matches ? 'auto' : 'smooth' }) }
onMounted(() => {
  update()
  addEventListener('scroll', update, { passive: true })
  addEventListener('resize', update)
})
onBeforeUnmount(() => {
  removeEventListener('scroll', update)
  removeEventListener('resize', update)
})
</script>

<template>
  <button v-if="written && shown" type="button" class="back-to-top" :style="{ bottom: 24 + lift + 'px' }" aria-label="Back to top" @click="up"><Icon name="arrow-up" /></button>
</template>
