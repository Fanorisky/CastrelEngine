<script setup>
import { computed, ref, shallowRef } from 'vue'

const bars = [
  ['millis', 'Frame'],
  ['wait', 'Wait'],
  ['swapMillis', 'Swap'],
  ['gcMillis', 'GC pause'],
  ['gcSweepMillis', 'Sweep']
]
const fields = [...bars.map(([field]) => field), 'wanted', 'allocations', 'previewReadbacks']
// Two rows from the same allocation test, rounded to hundredths of a millisecond.
const sample = [
  { number: 11, millis: 16.60, wait: 7.28, swapMillis: 0.03, gcMillis: 7.89, gcSweepMillis: 0.26, wanted: 16.67, allocations: 20000, previewReadbacks: 0 },
  { number: 144, millis: 89.69, wait: 89.07, swapMillis: 0.02, gcMillis: 0, gcSweepMillis: 0, wanted: 16.67, allocations: 20000, previewReadbacks: 0 }
]
const frames = shallowRef(sample)
const index = ref(1)
const frame = computed(() => frames.value[index.value])
const hasGC = computed(() => frames.value.some(f => f.gcMillis > 0))
const scale = computed(() => Math.max(1, frame.value.wanted, frame.value.millis))
const error = ref('')
const loading = ref(false)
const picker = ref()

function largest(key) {
  index.value = frames.value.reduce((best, row, i, all) => row[key] > all[best][key] ? i : best, 0)
}

function reset() {
  frames.value = sample
  largest('millis')
  error.value = ''
}

async function openReport() {
  const file = picker.value.files[0]
  if (!file) return
  picker.value.value = ''
  loading.value = true
  error.value = ''
  try {
    if (file.size > 16 * 1024 * 1024) {
      error.value = 'Choose a report of 16 MiB or less. Try a ten-second recording from F3.'
      return
    }
    const { columns, frames: rows } = JSON.parse(await file.text())
    if (!Array.isArray(columns) || !Array.isArray(rows) || !rows.length) throw new Error()
    const positions = fields.map(key => columns.indexOf(key))
    if (positions.includes(-1)) {
      error.value = 'This report lacks frame timing or GC columns. Record it again with the current engine.'
      return
    }
    frames.value = rows.map((row, i) => {
      if (!Array.isArray(row)) throw new Error()
      const result = { number: i + 1 }
      for (const [j, at] of positions.entries()) {
        const value = row[at]
        if (!Number.isFinite(value) || value < 0) throw new Error()
        result[fields[j]] = value
      }
      return result
    })
    largest('millis')
  } catch {
    error.value = 'Choose a Castrel JSON report with at least one complete frame.'
  } finally {
    loading.value = false
  }
}
</script>

<template>
  <section class="frame-report" aria-label="Frame inspector">
    <div class="row">
      <strong>{{ frames === sample ? 'Example recording' : frames.length === 1 ? '1 frame loaded' : frames.length + ' frames loaded' }}</strong>
      <button v-if="frames !== sample" :disabled="loading" @click="reset">Use example</button>
      <button class="open" :disabled="loading" @click="picker.click()">{{ loading ? 'Reading…' : 'Open report' }}</button>
      <input ref="picker" type="file" accept=".json,application/json" hidden @change="openReport">
    </div>
    <div class="note">Files stay in your browser. Up to 16 MiB.</div>
    <div v-if="error" role="alert">{{ error }}</div>
    <div class="row controls">
      <button @click="largest('millis')">Slowest frame</button>
      <button :disabled="!hasGC" @click="largest('gcMillis')">Most GC time</button>
    </div>
    <div class="row" aria-live="polite">
      <strong>Frame {{ frame.number }}</strong>
      <span>{{ frame.wanted ? 'Target ' + frame.wanted.toFixed(2) + ' ms' : 'No target' }}</span>
    </div>
    <input v-if="frames !== sample && frames.length > 1" v-model.number="index" type="range" aria-label="Select frame"
      :aria-valuetext="'Frame ' + frame.number" min="0" :max="frames.length - 1">
    <div v-for="[key, label] in bars" :key="key" class="timing">
      <span>{{ label }}</span>
      <div class="track">
        <div :class="key" :style="{ width: (frame[key] / scale * 100) + '%' }"></div>
        <i v-if="frame.wanted" :style="{ left: (frame.wanted / scale * 100) + '%' }"></i>
      </div>
      <span>{{ frame[key].toFixed(2) }} ms</span>
    </div>
    <div class="note">{{ frame.allocations.toLocaleString('en-US') }} allocations · {{ frame.previewReadbacks }} preview readbacks</div>
  </section>
</template>

<style scoped>
.frame-report {
  border: 1px solid var(--castrel-line);
  border-radius: 14px;
  padding: clamp(12px, 3vw, 22px);
  font-size: 14px;
  font-variant-numeric: tabular-nums;
  line-height: 1.6;
}
.row { display: flex; align-items: center; gap: 8px; flex-wrap: wrap; }
strong { margin-right: auto; font: 650 18px var(--castrel-head); }
button { padding: 6px 12px; border-radius: 8px; font-weight: 600; background: var(--castrel-quiet); color: var(--castrel-quiet-text); }
button:hover { background: var(--castrel-quiet-over); }
button:disabled { opacity: .6; cursor: default; }
button.open { background: var(--vp-c-brand-3); color: #fff; }
button.open:hover { background: #5c35b0; }
button:focus-visible { outline: 2px solid var(--vp-c-brand-1); outline-offset: 2px; }
.controls { margin: 16px 0; padding-block: 16px; border-block: 1px solid var(--castrel-line); }
.note { margin-top: 8px; color: var(--castrel-soft); font-size: 13px; }
[role=alert] { margin-top: 12px; color: var(--vp-c-danger-1); }
input[type=range] { width: 100%; accent-color: var(--vp-c-brand-1); cursor: pointer; }
.timing { display: grid; grid-template-columns: 5em 1fr 6em; align-items: center; gap: 8px; padding-top: 8px; }
.timing span:last-child { text-align: right; }
.track { height: 10px; position: relative; background: var(--castrel-tint); border-radius: 3px; }
.track div { height: 100%; background: var(--vp-c-brand-1); border-radius: inherit; max-width: 100%; }
.track .wait, .track .swapMillis { background: #159687; }
.track .gcMillis, .track .gcSweepMillis { background: #e37c42; }
.track i { position: absolute; top: -3px; bottom: -3px; border-left: 2px solid var(--vp-c-text-1); }
@media (max-width: 440px) {
  .frame-report { font-size: 13px; }
  strong { font-size: 16px; }
  .row:first-child strong { flex-basis: 100%; }
  button { padding: 6px 8px; }
}
</style>
