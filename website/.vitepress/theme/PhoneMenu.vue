<script setup>
import { onBeforeUnmount, onMounted, ref } from 'vue'

const root = ref(null)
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
  <span ref="root" hidden />
</template>
