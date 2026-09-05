<script setup>
import { computed } from 'vue'
import { useData } from 'vitepress'
import ApiFinder from './ApiFinder.vue'
import GuideFilter from './GuideFilter.vue'
import Icon from './Icon.vue'

const { page } = useData()
const api = computed(() => page.value.relativePath.startsWith('api/'))
const close = () => document.querySelector('.VPBackdrop')?.click()
</script>

<template>
  <div class="sidebar-title">Pages<button type="button" aria-label="Close the list of pages" @click="close"><Icon name="x" /></button></div>
  <ApiFinder v-if="api" />
  <GuideFilter v-else />
</template>
