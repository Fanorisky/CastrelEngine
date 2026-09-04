<script setup>
import { withBase } from 'vitepress'
import Icon from './Icon.vue'
</script>

<template>
  <main class="castrel page">
    <div class="wrap not-found">
      <h1>This page does not exist</h1>
      <p class="lead">The link may be old. These places lead on.</p>
      <div class="actions">
        <a class="button" :href="withBase('/')"><Icon name="house" />Home</a>
        <a class="button quiet" :href="withBase('/guide/')"><Icon name="book-open" />Docs</a>
        <a class="button quiet" :href="withBase('/samples/')"><Icon name="layout-grid" />Samples</a>
      </div>
    </div>
  </main>
</template>
