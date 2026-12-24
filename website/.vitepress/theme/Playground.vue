<script setup>
import { computed, nextTick, onBeforeUnmount, onMounted, ref, shallowRef } from 'vue'
import { withBase } from 'vitepress'
import { sampleGroups, samples } from './games.mjs'
import { assetNames, compile, decode, encode, highlight, pack, validName } from './playground.mjs'

const shaderPrograms = {
  waves: { title: 'Color waves', help: 'Edit waves.rksl while it runs' },
  dissolve: { title: 'Dissolve', help: 'Move the mouse to dissolve the ship' },
  swarm: { title: 'Swarm', help: 'Hold the mouse button to lead the sparks' },
  sea: { title: 'Rolling sea', help: 'Edit sea.rksl while it runs' }
}
const groups = [{ title: 'Shaders', samples: shaderPrograms }, ...sampleGroups]
const sampleFiles = import.meta.glob('../../samples/*.rook', { query: '?raw', import: 'default' })
const programFiles = import.meta.glob('../../playground/programs/*/*', { query: '?raw', import: 'default' })
const storage = 'castrel-playground'

const files = ref({ 'main.rook': '' })
const active = ref('main.rook')
const example = ref('')
const draft = shallowRef(null)
const own = shallowRef(new Map())
const problems = ref('')
const output = ref([])
const state = ref('idle')
const ratio = ref('16 / 9')
const run = ref(0)
const notice = ref('')
const assets = ref([])
const frame = ref(null)
const field = ref(null)
const log = ref(null)
let game = null
let timer
let edits = 0
let failed = false

const source = computed({
  get: () => files.value[active.value],
  set: text => {
    files.value[active.value] = text
    changed()
  }
})
const html = computed(() => highlight(source.value) + '\n')
const errors = computed(() => problems.value.split('\n').filter(Boolean).map(text => {
  const at = /^([\w/-]+\.(?:rook|rksl)):(\d+):/.exec(text)
  return at && at[1] in files.value ? { text, file: at[1], line: +at[2] } : { text }
}))
const badLines = computed(() => new Set(errors.value.filter(e => e.file === active.value).map(e => e.line)))
const lineCount = computed(() => source.value.split('\n').length)
const item = computed(() => shaderPrograms[example.value] || samples[example.value])
const keys = computed(() => item.value?.keys || [])

function changed() {
  edits++
  example.value = ''
  draft.value = files.value
  notice.value = ''
  try { localStorage.setItem(storage, JSON.stringify(files.value)) } catch {}
  clearTimeout(timer)
  timer = setTimeout(check, 350)
}

// Finds mistakes while you type. Valid shaders go straight to the running game.
async function check() {
  const current = edits
  const snapshot = { ...files.value }
  const { text } = await compile(snapshot, false)
  if (current !== edits) return
  problems.value = text
  if (state.value !== 'running' || !game || text.startsWith('The compiler')) return
  for (const [name, code] of Object.entries(snapshot)) {
    if (!name.endsWith('.rksl') || game.files[name] === code || !(name in game.files)) continue
    if (text.split('\n').some(line => line.startsWith(name + ':'))) continue
    send({ castrel: 'write', name, text: code })
    game.files[name] = code
  }
}

const send = (message, transfer) => frame.value?.contentWindow?.postMessage(message, location.origin, transfer)

function stop() {
  game = null
  state.value = 'idle'
}

async function start() {
  clearTimeout(timer)
  stop()
  const current = ++run.value
  output.value = []
  failed = false
  state.value = 'compiling'
  const snapshot = { ...files.value }
  const { text, game: code } = await compile(snapshot, true)
  if (current !== run.value) return
  problems.value = text
  if (!code) return stop()
  try {
    const data = await pack(code, snapshot, own.value)
    if (current !== run.value) return
    game = { files: snapshot, data }
    state.value = 'running'
  } catch (error) {
    problems.value = error.message
    stop()
  }
}

async function print(text, bad) {
  output.value.push({ text, bad })
  if (output.value.length > 500) output.value.splice(0, output.value.length - 500)
  await nextTick()
  if (log.value) log.value.scrollTop = log.value.scrollHeight
}

function receive({ data, source: from, origin }) {
  if (origin !== location.origin || !frame.value || from !== frame.value.contentWindow || !data?.castrel) return
  if (data.castrel === 'ready' && game) {
    send({ castrel: 'start', game: game.data }, [game.data.buffer])
    frame.value.focus()
  } else if (data.castrel === 'frame') ratio.value = data.width + ' / ' + data.height
  else if (data.castrel === 'print') print(data.text)
  else if (data.castrel === 'log') {
    // The error message below repeats the reason and the lines after it.
    if (data.text.startsWith('Castrel Web fatal')) failed = true
    if (!failed && !/^(Castrel (OpenGL|renderer)|\[castrel\] reloaded)/.test(data.text)) print(data.text, true)
  }
  else if (data.castrel === 'error') {
    print(data.text.replaceAll('/work/', '').replace('instruction limit exceeded',
      'one frame took too long, so the game was stopped. Look for a loop that never ends'), true)
  }
}

async function open(id) {
  stop()
  const next = {}
  if (id === '') Object.assign(next, draft.value)
  else if (id in samples) next['main.rook'] = await sampleFiles[`../../samples/${id}.rook`]()
  else {
    const folder = `../../playground/programs/${id}/`
    next['main.rook'] = ''
    for (const path of Object.keys(programFiles).sort()) {
      if (path.startsWith(folder)) next[path.slice(folder.length)] = await programFiles[path]()
    }
  }
  edits++
  clearTimeout(timer)
  files.value = next
  active.value = id in shaderPrograms ? Object.keys(next).find(name => name.endsWith('.rksl')) : 'main.rook'
  example.value = id
  problems.value = ''
  output.value = []
  notice.value = ''
}

async function pickExample(id) {
  await open(id)
  history.replaceState(history.state, '', id ? '#' + id : location.pathname)
  start()
}

function addFile() {
  const name = prompt('Name of the new file, such as glow.rksl or enemy.rook')?.trim()
  if (!name) return
  if (!validName(name) || name in files.value) {
    notice.value = 'Choose a new name that ends with .rksl or .rook'
    return
  }
  const title = name.split('/').pop().split('.')[0].replace(/[^A-Za-z0-9]/g, '').replace(/^[^A-Za-z]*(.?)/, (_, c) => (c || 'N').toUpperCase())
  files.value[name] = name.endsWith('.rksl')
    ? `shader ${title} {\n    fragment fn main(input: SpriteInput) -> Vec4 {\n        return input.pixel\n    }\n}\n` : ''
  active.value = name
  changed()
}

function removeFile() {
  if (!confirm('Remove ' + active.value + '?')) return
  delete files.value[active.value]
  active.value = 'main.rook'
  changed()
}

async function addAssets(event) {
  const next = new Map(own.value)
  for (const file of event.target.files) {
    if (file.size > 16 * 1024 * 1024) notice.value = file.name + ' is larger than 16 MB'
    else next.set(file.name, new Uint8Array(await file.arrayBuffer()))
  }
  event.target.value = ''
  own.value = next
}

async function share() {
  const hash = example.value ? example.value : 'code=' + await encode(files.value)
  history.replaceState(history.state, '', '#' + hash)
  try {
    await navigator.clipboard.writeText(location.href)
    notice.value = own.value.size ? 'Link copied. Your own asset files are not part of it.' : 'Link copied'
  } catch {
    notice.value = 'Copy the address of this page to share the code'
  }
}

async function jump(error) {
  if (!error.file) return
  active.value = error.file
  await nextTick()
  const lines = source.value.split('\n')
  const from = lines.slice(0, error.line - 1).reduce((sum, line) => sum + line.length + 1, 0)
  field.value.focus()
  field.value.setSelectionRange(from, from + (lines[error.line - 1] || '').length)
  field.value.closest('.pg-code').scrollTop = Math.max(0, (error.line - 6) * 21)
}

async function insert(text) {
  const { selectionStart: from, selectionEnd: to } = field.value
  source.value = source.value.slice(0, from) + text + source.value.slice(to)
  await nextTick()
  field.value.setSelectionRange(from + text.length, from + text.length)
}

let released = false
function key(event) {
  if (event.key === 'Enter' && (event.ctrlKey || event.metaKey)) {
    event.preventDefault()
    start()
  } else if (event.key === 'Enter' && !event.shiftKey && !event.isComposing) {
    event.preventDefault()
    const before = source.value.slice(0, field.value.selectionStart)
    insert('\n' + before.split('\n').pop().match(/^ */)[0] + (/\{\s*$/.test(before) ? '    ' : ''))
  } else if (event.key === 'Tab' && !event.shiftKey && !released) {
    event.preventDefault()
    insert('    ')
  }
  released = event.key === 'Escape'
}
const press = (code, down) => frame.value?.contentWindow?.castrelKey?.(code, down)

async function readHash() {
  const hash = location.hash.slice(1)
  if (hash.startsWith('code=')) {
    try {
      const shared = await decode(hash.slice(5))
      stop()
      edits++
      files.value = shared
      draft.value = shared
      active.value = 'main.rook'
      example.value = ''
      problems.value = ''
      output.value = []
      notice.value = 'Someone shared this program. Press Run to play it.'
      return
    } catch {
      notice.value = 'This link is damaged'
    }
  } else if (hash in samples || hash in shaderPrograms) return open(hash)
  await open(draft.value ? '' : 'waves')
}

onMounted(async () => {
  addEventListener('message', receive)
  addEventListener('hashchange', readHash)
  try {
    const saved = JSON.parse(localStorage.getItem(storage))
    if (typeof saved?.['main.rook'] === 'string') draft.value = saved
  } catch {}
  await readHash()
  assets.value = [...(await assetNames()).keys()].filter(name => !/\.(txt|rksl)$/i.test(name)).sort()
})
onBeforeUnmount(() => {
  removeEventListener('message', receive)
  removeEventListener('hashchange', readHash)
  clearTimeout(timer)
})
</script>

<template>
  <main class="castrel playground">
    <div class="pg-bar">
      <h1>Playground</h1>
      <select :value="example" aria-label="Example" @change="pickExample($event.target.value)">
        <option v-if="draft || !example" value="">Your program</option>
        <optgroup v-for="group in groups" :key="group.title" :label="group.title">
          <option v-for="(entry, id) in group.samples" :key="id" :value="id">{{ entry.title }}</option>
        </optgroup>
      </select>
      <p role="status">{{ notice }}</p>
      <button type="button" @click="share">Copy link</button>
      <button v-if="state !== 'idle'" type="button" @click="run++; stop()">Stop</button>
      <button type="button" class="pg-run" title="Ctrl+Enter" @click="start">{{ state === 'idle' ? 'Run' : 'Restart' }}</button>
    </div>
    <div class="pg-panes">
      <div class="pg-editor">
        <div class="pg-tabs" role="tablist" aria-label="Files">
          <button
            v-for="(_, name) in files" :key="name" type="button" role="tab" :aria-selected="name === active"
            :class="{ bad: errors.some(e => e.file === name) }" @click="active = name"
          >{{ name }}</button>
          <button type="button" class="pg-small" aria-label="Add a file" @click="addFile">+</button>
          <button v-if="active !== 'main.rook'" type="button" class="pg-small" @click="removeFile">Remove</button>
        </div>
        <div class="pg-code">
          <div class="pg-lines" aria-hidden="true"><span v-for="n in lineCount" :key="n" :class="{ bad: badLines.has(n) }">{{ n }}</span></div>
          <div class="pg-text">
            <pre aria-hidden="true"><code v-html="html"></code></pre>
            <textarea
              ref="field" v-model="source" :aria-label="'Edit ' + active + '. Press Escape, then Tab, to leave the editor.'"
              spellcheck="false" autocapitalize="off" autocomplete="off" autocorrect="off" wrap="off" @keydown="key"
            ></textarea>
          </div>
        </div>
      </div>
      <div class="pg-side">
        <div class="player">
          <div class="player-screen" :style="{ aspectRatio: ratio }">
            <iframe
              v-if="state === 'running'" ref="frame" :key="run" :src="withBase('/play/index.html') + '?live'"
              title="Your game" allow="autoplay; fullscreen; gamepad"
            ></iframe>
            <button v-else type="button" class="pg-start" :disabled="state === 'compiling'" @click="start">
              {{ state === 'compiling' ? 'Compiling' : 'Run' }}
            </button>
          </div>
          <div v-if="state === 'running' && keys.length" class="player-keys">
            <button
              v-for="[code, label, name] in keys" :key="code" type="button" :aria-label="name"
              @pointerdown.prevent="$event.currentTarget.setPointerCapture($event.pointerId); press(code, true)"
              @pointerup="press(code, false)" @pointercancel="press(code, false)" @contextmenu.prevent
            >{{ label }}</button>
          </div>
          <div v-if="item" class="player-bar"><p>{{ item.help }}</p></div>
        </div>
        <div ref="log" class="pg-output" tabindex="0" role="log" aria-label="Problems and output">
          <button v-for="(error, n) in errors" :key="'e' + n" type="button" class="bad" @click="jump(error)">{{ error.text }}</button>
          <span v-for="(line, n) in output" :key="n" :class="{ bad: line.bad }">{{ line.text }}</span>
          <p v-if="!errors.length && !output.length">Problems and print() appear here.</p>
        </div>
        <details class="pg-assets">
          <summary>Images, sounds and models</summary>
          <p>Use these names in your code, such as <code>texture("ship.png")</code>.</p>
          <ul>
            <li v-for="name in own.keys()" :key="name"><code>{{ name }}</code> (yours)</li>
            <li v-for="name in assets" :key="name"><code>{{ name }}</code></li>
          </ul>
          <label>Add your own files <input type="file" multiple @change="addAssets"></label>
          <p>They stay on this page and are gone after you close it.</p>
        </details>
        <p class="pg-note">Everything compiles and runs in your browser. Shader edits change the running game. Press Ctrl+Enter to restart after changing Rook code. <a :href="withBase('/guide/shaders.html')">Shader guide</a></p>
      </div>
    </div>
  </main>
</template>
