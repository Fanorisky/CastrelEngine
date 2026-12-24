<script setup>
import { withBase } from 'vitepress'
import DemoPlayer from './DemoPlayer.vue'
import { samples } from './games.mjs'

const props = defineProps({ id: { type: String, required: true } })
const sample = samples[props.id]
</script>

<template>
  <figure class="live-sample">
    <DemoPlayer :id="id" />
    <figcaption>{{ sample.text }} <a :href="withBase('/samples/' + id + '.html')">View its source</a></figcaption>
  </figure>
</template>
