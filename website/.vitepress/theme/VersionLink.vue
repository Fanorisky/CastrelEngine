<script setup>
import { release } from '../guide.mjs'
import Icon from './Icon.vue'
</script>

<template>
  <a class="version-link" href="https://github.com/Fanorisky/CastrelEngine/blob/main/CHANGELOG.md" target="_blank" rel="noreferrer" :aria-label="'Draft version ' + release + ', changelog'"><Icon name="tag" />v{{ release }} draft</a>
</template>
