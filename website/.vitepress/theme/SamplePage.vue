<script setup>
import { computed } from 'vue'
import { useRouter, withBase } from 'vitepress'
import modules from '../generated/api-index.json'
import { sampleGroups, samples } from './games.mjs'
import Icon from './Icon.vue'
import DemoPlayer from './DemoPlayer.vue'

const props = defineProps({ id: { type: String, required: true } })
const sample = computed(() => samples[props.id])
const router = useRouter()
const ids = Object.keys(samples)
const page = id => withBase('/samples/' + id + '.html')
const group = computed(() => sampleGroups.find(g => props.id in g.samples))
const index = computed(() => ids.indexOf(props.id))
const previous = computed(() => ids[index.value - 1])
const next = computed(() => ids[index.value + 1])
const links = computed(() => sample.value.modules.map(name => modules.find(m => m.name === name)).filter(Boolean))
</script>

<template>
  <main class="castrel page">
    <nav class="sample-tabs" aria-label="Samples">
      <div class="wrap">
        <select :value="id" aria-label="Choose a sample" @change="router.go(page($event.target.value))">
          <optgroup v-for="g in sampleGroups" :key="g.title" :label="g.title">
            <option v-for="(item, key) in g.samples" :key="key" :value="key" :selected="key === id">{{ item.title }}</option>
          </optgroup>
        </select>
        <a v-for="(item, key) in group.samples" :key="key" :href="page(key)" :aria-current="key === id ? 'page' : undefined">{{ item.title }}</a>
      </div>
    </nav>
    <div class="wrap sample-body">
      <h1>{{ sample.title }}</h1>
      <p class="lead">{{ sample.text }}</p>
      <div class="code-and-play">
        <div class="code-pane"><slot /></div>
        <div class="sample-side">
          <DemoPlayer :id="id" :key="id" />
          <div class="actions">
            <a class="button quiet small" :href="withBase('/playground.html') + '#' + id"><Icon name="pencil" />Edit in the playground</a>
            <a class="button quiet small" :href="'https://github.com/Fanorisky/CastrelEngine/blob/main/website/samples/' + id + '.rook'"><Icon name="file-text" />View the file</a>
          </div>
          <p>Uses <template v-for="(m, i) in links" :key="m.name"><template v-if="i">, </template><a :href="withBase(m.href)"><code>{{ m.name }}</code></a></template></p>
        </div>
      </div>
      <nav class="sample-next" aria-label="More samples">
        <a v-if="previous" :href="page(previous)"><span><Icon name="arrow-right" class="back" />Previous</span>{{ samples[previous].title }}</a>
        <a v-if="next" class="forward" :href="page(next)"><span>Next<Icon name="arrow-right" /></span>{{ samples[next].title }}</a>
      </nav>
    </div>
  </main>
</template>
