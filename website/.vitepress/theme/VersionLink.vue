<script setup>
import { release } from '../guide.mjs'
import Icon from './Icon.vue'
</script>

<template>
  <a class="version-link" :href="'https://github.com/Fanorisky/CastrelEngine/releases/tag/v' + release" target="_blank" rel="noreferrer" :aria-label="'Castrel ' + release + ' release notes'"><Icon name="tag" />v{{ release }}</a>
</template>
