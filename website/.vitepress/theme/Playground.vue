<script setup>
import { computed, nextTick, onBeforeUnmount, onMounted, reactive, ref, shallowRef, watch } from 'vue'
import { useData, withBase } from 'vitepress'
import { VPLink } from 'vitepress/theme'
import { sampleGroups, samples } from './games.mjs'
import Icon from './Icon.vue'
import VersionLink from './VersionLink.vue'
import { ask, assetNames, decode, encode, loadPrograms, pack, project, savePrograms, validName } from './playground.mjs'

const shaderPrograms = {
  waves: { title: 'Color waves', help: 'Edit waves.rksl while it runs' },
  dissolve: { title: 'Dissolve', help: 'Move the mouse to dissolve the ship' },
  swarm: { title: 'Swarm', help: 'Hold the mouse button to lead the sparks' },
  sea: { title: 'Rolling sea', help: 'Edit sea.rksl while it runs' }
}
const groups = [{ title: 'Shaders', samples: shaderPrograms }, ...sampleGroups]
const sampleFiles = import.meta.glob('../../samples/*.{rook,rksl}', { query: '?raw', import: 'default' })
const programFiles = import.meta.glob('../../playground/programs/*/*', { query: '?raw', import: 'default' })
const layoutKey = 'castrel-playground-layout'
const starter = `import game

class Game extends App {
    var x: Float = 160

    override fn update(dt: Float) {
        if down("left") { this.x -= 160 * dt }
        if down("right") { this.x += 160 * dt }
        if down("pointer") { this.x = mouseX() }
    }

    override fn draw() {
        clear(0x171633)
        circle(this.x, 90, 12, 0xffc766)
    }
}

fn main() { run(Game(), 320, 180, "My game", 3) }
`

// Must match the narrow layout in style.css.
const narrowQuery = '(max-width: 559px), (max-width: 800px) and (orientation: portrait)'

const { theme } = useData()
const files = ref({ 'main.rook': '' })
const active = ref('main.rook')
const title = ref('')
const example = ref('')
const origin = ref('')
const program = ref('')
const programs = ref([])
const own = shallowRef(new Map())
const problems = ref([])
const output = ref([])
const state = ref('idle')
const fresh = ref('')
const reason = ref('')
const ratio = ref('16 / 9')
const run = ref(0)
const notice = ref('')
const assets = ref([])
const cursor = ref([1, 1])
const ready = ref(false)
const working = ref(false)
const tab = ref('output')
const wide = ref(false)
const narrow = ref(false)
const drawer = ref(false)
const results = ref(true)
const big = ref(false)
const typing = ref(false)
const menu = ref('')
const wanted = ref('')
const embed = ref(false)
const height = ref('')
const layout = reactive({ editor: 54, game: 62, library: true, results: true, wrap: null })
const frame = ref(null)
const host = ref(null)
const root = ref(null)
const panes = ref(null)
const side = ref(null)
const log = ref(null)
const shortcuts = ref(null)
const find = ref('')
let editor = null
let game = null
let timer
let edits = 0
let version = 0
let failed = false
let checking = false

const item = computed(() => shaderPrograms[origin.value] || samples[origin.value])
const keys = computed(() => item.value?.keys || [])
const mistakes = computed(() => problems.value.filter(problem => problem.error).length)
const found = computed(() => {
  const wanted = find.value.trim().toLowerCase()
  return groups.map(group => ({ title: group.title, entries: Object.entries(group.samples).filter(([, entry]) => entry.title.toLowerCase().includes(wanted)) }))
    .filter(group => group.entries.length)
})
const status = computed(() => {
  if (state.value === 'compiling') return 'Compiling'
  if (state.value === 'running') {
    if (fresh.value === 'restart') return 'The code has changed since Run'
    if (mistakes.value) return 'Running the last version that worked'
    return fresh.value === 'live' ? 'Running with your changes' : 'Running'
  }
  if (working.value) return ready.value ? 'Checking' : 'Loading the compiler'
  return mistakes.value ? 'Not ready to run' : 'Ready'
})
const library = computed(() => !embed.value && (wide.value ? layout.library : drawer.value))
const wrap = computed({ get: () => layout.wrap ?? narrow.value, set: on => { layout.wrap = on } })
const lines = computed(() => {
  const text = wanted.value.trim().toLowerCase()
  return text ? output.value.filter(line => line.text.toLowerCase().includes(text)) : output.value
})
const symbols = ['{', '}', '(', ')', '[', ']', '"', '.', ',', '=', '+', '-', '*', '/', '<', '>', '!', '&', '|', '$']

const store = () => {
  if (!savePrograms({ programs: programs.value, last: program.value })) notice.value = 'This browser does not keep your programs. Use Share to save them'
}

function edited(text) {
  files.value[active.value] = text
  changed()
}
function changed() {
  edits++
  notice.value = ''
  if (!program.value) {
    const name = title.value || 'My program'
    const id = 'p' + Date.now().toString(36)
    programs.value.unshift({ id, name, origin: origin.value, files: files.value })
    program.value = id
    title.value = name
    example.value = ''
    if (location.hash) history.replaceState(history.state, '', location.pathname + location.search)
  } else {
    const at = programs.value.findIndex(entry => entry.id === program.value)
    const [entry] = programs.value.splice(at, 1)
    programs.value.unshift({ ...entry, files: files.value })
  }
  store()
  clearTimeout(timer)
  timer = setTimeout(check, 300)
}

const isShader = name => name.endsWith('.rksl')
const codeOf = files => JSON.stringify(Object.entries(files).filter(([name]) => !isShader(name)).sort())

// Finds mistakes while you type, and hands valid changes to the running game.
async function check() {
  if (checking) return
  checking = true
  try {
    for (let current = -1; current !== edits;) {
      current = edits
      working.value = true
      const snapshot = { ...files.value }
      const playing = state.value === 'running' && game
      const send = playing && codeOf(snapshot) !== game.code
      const result = await ask('check', { files: snapshot, version: send ? ++version : 0 })
      if (current !== edits) continue
      problems.value = result.problems.filter(problem => !problem.file || problem.file in snapshot)
      if (!playing || playing !== game || state.value !== 'running') continue
      for (const [name, text] of Object.entries(snapshot)) {
        if (!isShader(name) || game.files[name] === text || !(name in game.files)) continue
        if (problems.value.some(problem => problem.error && problem.file === name)) continue
        tell({ castrel: 'write', name, text })
        game.files[name] = text
      }
      if (!send) continue
      if (result.restart) wait(result.restart.replace(', restart required', '').replaceAll('$', ''))
      else if (result.game) {
        game.next = codeOf(snapshot)
        tell({ castrel: 'code', code: result.game, version }, [result.game.buffer])
      }
    }
    ready.value = true
  } catch (error) {
    problems.value = [{ error: true, text: error.message }]
  } finally {
    working.value = false
    checking = false
  }
}
function wait(text) {
  fresh.value = 'restart'
  reason.value = text
}

const tell = (message, transfer) => frame.value?.contentWindow?.postMessage(message, location.origin, transfer)

function stop() {
  game = null
  state.value = 'idle'
  fresh.value = ''
  big.value = false
}

async function start() {
  clearTimeout(timer)
  stop()
  const current = ++run.value
  drawer.value = false
  menu.value = ''
  output.value = []
  failed = false
  state.value = 'compiling'
  if (tab.value === 'assets') tab.value = 'output'
  const snapshot = { ...files.value }
  try {
    const result = await ask('run', { files: snapshot, version: ++version })
    if (current !== run.value) return
    ready.value = true
    if (!result.game) {
      problems.value = result.problems
      tab.value = 'problems'
      results.value = true
      return stop()
    }
    const data = await pack(result.game, snapshot, own.value)
    if (current !== run.value) return
    game = { files: snapshot, data, code: codeOf(snapshot) }
    state.value = 'running'
    if (tab.value === 'problems') tab.value = 'output'
    check()
  } catch (error) {
    if (current !== run.value) return
    problems.value = [{ error: true, text: error.message }]
    tab.value = 'problems'
    results.value = true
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
    tell({ castrel: 'start', game: game.data }, [game.data.buffer])
    frame.value.focus()
  } else if (data.castrel === 'frame') ratio.value = data.width + ' / ' + data.height
  else if (data.castrel === 'print') print(data.text)
  else if (data.castrel === 'log') {
    const kept = /^\[rook\] keeping current code: (.*?)(?:, will retry)?$/.exec(data.text)
    if (kept) return wait(kept[1].replace(', restart required', '').replaceAll('$', ''))
    if (data.text.startsWith('[rook] reloaded')) {
      ask('adopted', { version: data.version }).catch(() => {})
      if (game) game.code = game.next
      reason.value = ''
      fresh.value = 'live'
      return
    }
    // The error message below repeats the reason and the lines after it.
    if (data.text.startsWith('Castrel Web fatal')) failed = true
    if (!failed && !/^(Castrel (OpenGL|renderer)|\[castrel\] reloaded)/.test(data.text)) print(data.text, true)
  } else if (data.castrel === 'error') {
    tab.value = 'output'
    wanted.value = ''
    results.value = true
    print(data.text.replaceAll('/work/', '').replace('instruction limit exceeded',
      'one frame took too long, so the game was stopped. Look for a loop that never ends'), true)
  }
}

function show(next, details) {
  stop()
  edits++
  clearTimeout(timer)
  files.value = next
  problems.value = []
  output.value = []
  notice.value = details.notice || ''
  title.value = details.title
  example.value = details.example || ''
  origin.value = details.origin || example.value
  program.value = details.program || ''
  editor.reset()
  active.value = details.file || 'main.rook'
  editor.open(active.value, next[active.value])
  drawer.value = false
  check()
}

async function openExample(id) {
  const next = {}
  if (id in samples) {
    next['main.rook'] = await sampleFiles[`../../samples/${id}.rook`]()
    const shader = sampleFiles[`../../samples/${id}.rksl`]
    if (shader) next[id + '.rksl'] = await shader()
  } else {
    const folder = `../../playground/programs/${id}/`
    next['main.rook'] = ''
    for (const path of Object.keys(programFiles).sort()) {
      if (path.startsWith(folder)) next[path.slice(folder.length)] = await programFiles[path]()
    }
  }
  show(next, { title: (shaderPrograms[id] || samples[id]).title, example: id, file: id in shaderPrograms ? Object.keys(next).find(isShader) : 'main.rook' })
}
async function pickExample(id) {
  await openExample(id)
  history.replaceState(history.state, '', location.pathname + location.search + '#' + id)
  start()
}
function openProgram(id) {
  const entry = programs.value.find(entry => entry.id === id)
  show({ ...entry.files }, { title: entry.name, program: id, origin: entry.origin })
  history.replaceState(history.state, '', location.pathname + location.search)
  store()
}
function newProgram() {
  const id = 'p' + Date.now().toString(36)
  const taken = programs.value.map(entry => entry.name)
  let name = 'My program'
  for (let n = 2; taken.includes(name); n++) name = 'My program ' + n
  programs.value.unshift({ id, name, files: { 'main.rook': starter } })
  openProgram(id)
}
function rename(entry) {
  const name = prompt('Name of the program', entry.name)?.trim()
  if (!name) return
  entry.name = name
  if (entry.id === program.value) title.value = name
  store()
}
function removeProgram(entry) {
  if (!confirm('Delete ' + entry.name + '? This cannot be undone.')) return
  programs.value = programs.value.filter(other => other !== entry)
  if (entry.id === program.value) {
    program.value = ''
    store()
    if (programs.value.length) openProgram(programs.value[0].id)
    else openExample('waves')
  } else store()
}

function openFile(name) {
  active.value = name
  editor.open(name, files.value[name])
  editor.mark(problems.value)
}
function addFile() {
  const name = prompt('Name of the new file, such as glow.rksl or enemy.rook')?.trim()
  if (!name) return
  if (!validName(name) || name in files.value) {
    notice.value = 'Choose a new name that ends with .rksl or .rook'
    return
  }
  const word = name.split('/').pop().split('.')[0].replace(/[^A-Za-z0-9]/g, '').replace(/^[^A-Za-z]*(.?)/, (_, c) => (c || 'N').toUpperCase())
  files.value[name] = isShader(name)
    ? `shader ${word} {\n    fragment fn main(input: SpriteInput) -> Vec4 {\n        return input.pixel\n    }\n}\n` : ''
  openFile(name)
  changed()
}
function removeFile(name) {
  if (!confirm('Remove ' + name + '?')) return
  if (name === active.value) openFile('main.rook')
  delete files.value[name]
  editor.forget(name)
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
  await ask('assets', { names: [...new Set([...(await assetNames()).keys(), ...next.keys()])] })
  check()
}

async function share() {
  menu.value = ''
  const hash = example.value ? example.value : 'code=' + await encode(files.value)
  history.replaceState(history.state, '', location.pathname + '#' + hash)
  try {
    await navigator.clipboard.writeText(location.href)
    notice.value = own.value.size ? 'Link copied. Your own asset files are not part of it.' : 'Link copied'
  } catch {
    notice.value = 'Copy the address of this page to share the code'
  }
}
async function copyOutput() {
  try {
    await navigator.clipboard.writeText(lines.value.map(line => line.text).join('\n'))
    notice.value = 'Output copied'
  } catch {
    notice.value = 'This browser did not allow copying'
  }
}
async function download() {
  menu.value = ''
  const { name, data } = await project(title.value, files.value, own.value)
  const link = document.createElement('a')
  link.href = URL.createObjectURL(data)
  link.download = name
  link.click()
  setTimeout(() => URL.revokeObjectURL(link.href), 60000)
  notice.value = 'Unpack ' + name + ' and start it with rook run'
}
const whole = () => window.open(location.pathname + '#' + (example.value || location.hash.slice(1)), '_blank')

async function jump(problem) {
  if (!(problem.file in files.value)) return
  big.value = false
  if (narrow.value) results.value = false
  if (problem.file !== active.value) openFile(problem.file)
  await nextTick()
  editor.select(problem.line, problem.column)
}
const press = (code, down) => frame.value?.contentWindow?.castrelKey?.(code, down)

// Drags or moves a border between two panes. The size is a part of 100.
function resize(name, event) {
  const box = (name === 'editor' ? panes : side).value.getBoundingClientRect()
  const set = value => { layout[name] = Math.round(Math.min(80, Math.max(20, value)) * 10) / 10 }
  if (event.type === 'keydown') {
    const step = { ArrowLeft: -2, ArrowUp: -2, ArrowRight: 2, ArrowDown: 2 }[event.key]
    if (!step) return
    event.preventDefault()
    set(layout[name] + step)
  } else {
    event.preventDefault()
    const bar = event.currentTarget
    bar.setPointerCapture(event.pointerId)
    root.value.classList.add('resizing')
    bar.onpointermove = move => set(name === 'editor' ? 100 * (move.clientX - box.left) / box.width : 100 * (move.clientY - box.top) / box.height)
    bar.onpointerup = bar.onpointercancel = () => {
      bar.onpointermove = bar.onpointerup = bar.onpointercancel = null
      root.value?.classList.remove('resizing')
    }
  }
}
watch(layout, value => { try { localStorage.setItem(layoutKey, JSON.stringify(value)) } catch {} })
watch(wrap, on => editor?.wrap(on))
watch(problems, value => editor?.mark(value))

// The playground fills the window, or what the keyboard of a phone leaves of it.
function fit() {
  if (!root.value) return
  const top = root.value.getBoundingClientRect().top + scrollY
  const room = (visualViewport?.height || innerHeight) - top
  height.value = Math.max(280, Math.round(room)) + 'px'
}
// A narrow screen with an open keyboard has no room for the game next to the code.
function keyboard() {
  const room = (visualViewport?.height || innerHeight) * (visualViewport?.scale || 1)
  typing.value = narrow.value && innerHeight - room > 140 && document.activeElement !== frame.value
}
let wideMedia
let narrowMedia
function measure() {
  if (wide.value !== wideMedia.matches) drawer.value = false
  if (narrow.value !== narrowMedia.matches) results.value = !narrowMedia.matches && layout.results
  wide.value = wideMedia.matches
  narrow.value = narrowMedia.matches
  fit()
  keyboard()
}
function toggleLibrary() {
  menu.value = ''
  if (wide.value) layout.library = !layout.library
  else drawer.value = !drawer.value
}
function toggleResults() {
  results.value = !results.value
  if (!narrow.value) layout.results = results.value
}
function openTab(name) {
  tab.value = name
  if (!results.value) toggleResults()
}
const toggleMenu = name => { menu.value = menu.value === name ? '' : name }
function close(event) {
  if (event.key !== 'Escape') return
  drawer.value = false
  menu.value = ''
}
function outside(event) {
  if (menu.value && !event.target.closest('.pg-more')) menu.value = ''
}
function left() {
  if (document.activeElement === frame.value) menu.value = ''
}

async function readHash() {
  const hash = decodeURIComponent(location.hash.slice(1))
  let damaged = ''
  if (hash.startsWith('code=')) {
    try {
      return show(await decode(hash.slice(5)), { title: 'Shared program', notice: 'Someone shared this program. Press Run to play it.' })
    } catch {
      damaged = 'This link is damaged'
    }
  } else if (hash in samples || hash in shaderPrograms) return openExample(hash)
  const last = programs.value.find(entry => entry.id === program.value) || programs.value[0]
  if (last && !embed.value) show({ ...last.files }, { title: last.name, program: last.id, origin: last.origin })
  else await openExample('waves')
  if (damaged) notice.value = damaged
}

onMounted(async () => {
  embed.value = new URLSearchParams(location.search).has('embed')
  document.documentElement.classList.add('pg-page')
  document.documentElement.classList.toggle('pg-embed', embed.value)
  try { Object.assign(layout, JSON.parse(localStorage.getItem(layoutKey))) } catch {}
  results.value = layout.results
  wideMedia = matchMedia('(min-width: 1200px)')
  narrowMedia = matchMedia(narrowQuery)
  const saved = loadPrograms()
  programs.value = saved.programs
  program.value = saved.last
  addEventListener('message', receive)
  addEventListener('hashchange', readHash)
  addEventListener('resize', measure)
  addEventListener('blur', left)
  addEventListener('keydown', close)
  addEventListener('pointerdown', outside)
  visualViewport?.addEventListener('resize', measure)
  measure()
  const { createEditor } = await import('./editor.mjs')
  if (!host.value) return
  editor = createEditor(host.value, {
    changed: edited,
    moved: (line, column) => { cursor.value = [line, column] },
    run: start,
    define: (file, line, column) => { if (file in files.value) jump({ file, line, column }) }
  })
  editor.wrap(wrap.value)
  await readHash()
  assets.value = [...(await assetNames()).keys()].filter(name => !/\.(txt|rksl)$/i.test(name)).sort()
})
onBeforeUnmount(() => {
  document.documentElement.classList.remove('pg-page', 'pg-embed')
  removeEventListener('message', receive)
  removeEventListener('hashchange', readHash)
  removeEventListener('resize', measure)
  removeEventListener('blur', left)
  removeEventListener('keydown', close)
  removeEventListener('pointerdown', outside)
  visualViewport?.removeEventListener('resize', measure)
  clearTimeout(timer)
  editor?.destroy()
})
</script>

<template>
  <main ref="root" class="castrel playground" :class="{ running: state !== 'idle', typing, big, folded: !results }" :style="{ height }">
    <h1 class="visually-hidden">Playground</h1>
    <div class="pg-bar">
      <template v-if="!embed">
        <VPLink class="pg-logo" href="/" aria-label="Castrel home"><img :src="withBase('/generated/castrel.svg')" width="30" height="30" alt=""><span>Playground</span></VPLink>
        <button type="button" class="pg-list" aria-label="Programs" title="Programs and examples" :aria-expanded="library" @click="toggleLibrary"><Icon name="panel-left" /></button>
      </template>
      <button type="button" class="pg-run" title="Ctrl+Enter" :aria-label="state === 'idle' ? 'Run' : 'Restart'" @click="start"><Icon :name="state === 'idle' ? 'play' : 'rotate-ccw'" /><span>{{ state === 'idle' ? 'Run' : 'Restart' }}</span></button>
      <button v-if="state !== 'idle'" type="button" class="pg-stop" aria-label="Stop" @click="run++; stop()"><Icon name="square" /><span>Stop</span></button>
      <strong class="pg-title" :title="title">{{ title }}</strong>
      <p role="status">{{ notice }}</p>
      <button v-if="embed" type="button" @click="whole">Open in Playground</button>
      <template v-else>
        <button type="button" class="pg-share" @click="share"><Icon name="link" />Copy link</button>
        <div class="pg-more">
          <button type="button" aria-label="More" title="More" :aria-expanded="menu === 'more'" @click="toggleMenu('more')"><Icon name="ellipsis" /></button>
          <div v-if="menu === 'more'" class="pg-menu">
            <button type="button" class="pg-share-too" @click="share"><Icon name="link" />Copy link</button>
            <button type="button" @click="download"><Icon name="download" />Download as a project</button>
            <button type="button" @click="menu = ''; editor.format()"><Icon name="braces" />Format the code</button>
          </div>
        </div>
        <div class="pg-more">
          <button type="button" aria-label="Castrel pages" title="Castrel pages" :aria-expanded="menu === 'site'" @click="toggleMenu('site')"><Icon name="grip" /></button>
          <nav v-if="menu === 'site'" class="pg-menu" aria-label="Castrel">
            <VPLink v-for="page in theme.nav" :key="page.link" :href="page.link" :aria-current="page.link === '/playground' ? 'page' : null"><span v-html="page.text"></span></VPLink>
            <hr>
            <VPLink v-for="link in theme.socialLinks" :key="link.link" :href="link.link" no-icon><span><Icon name="arrow-up-right" />GitHub</span></VPLink>
            <VersionLink />
          </nav>
        </div>
      </template>
    </div>
    <div class="pg-work">
      <div v-if="drawer && !wide" class="pg-shade" @click="drawer = false"></div>
      <aside v-if="library" class="pg-library" aria-label="Programs">
        <div class="pg-library-head">
          <strong>Programs</strong>
          <button v-if="!wide" type="button" aria-label="Close the list of programs" @click="drawer = false"><Icon name="x" /></button>
        </div>
        <button type="button" class="pg-new" @click="newProgram"><Icon name="plus" />New program</button>
        <h2 v-if="programs.length">Yours</h2>
        <div v-for="entry in programs" :key="entry.id" class="pg-entry" :class="{ on: entry.id === program }">
          <button type="button" @click="openProgram(entry.id)">{{ entry.name }}</button>
          <button type="button" :aria-label="'Rename ' + entry.name" title="Rename" @click="rename(entry)"><Icon name="pencil" /></button>
          <button type="button" :aria-label="'Delete ' + entry.name" title="Delete" @click="removeProgram(entry)"><Icon name="trash-2" /></button>
        </div>
        <h2>Examples</h2>
        <input v-model="find" type="search" placeholder="Find an example" aria-label="Find an example">
        <template v-for="group in found" :key="group.title">
          <h3>{{ group.title }}</h3>
          <div v-for="[id, entry] in group.entries" :key="id" class="pg-entry" :class="{ on: id === example }">
            <button type="button" @click="pickExample(id)">{{ entry.title }}</button>
          </div>
        </template>
      </aside>
      <div ref="panes" class="pg-panes" :style="{ '--editor': layout.editor + 'fr', '--rest': 100 - layout.editor + 'fr' }">
        <section class="pg-editor" aria-label="Code">
          <div class="pg-head">
            <div class="pg-tabs" role="tablist" aria-label="Files">
              <span v-for="(_, name) in files" :key="name" class="pg-tab" :class="{ on: name === active }" role="presentation">
                <button type="button" role="tab" :aria-selected="name === active" :class="{ bad: problems.some(p => p.error && p.file === name) }" @click="openFile(name)">{{ name }}</button>
                <button v-if="name !== 'main.rook'" type="button" class="pg-small" :aria-label="'Remove ' + name" :title="'Remove ' + name" @click="removeFile(name)"><Icon name="x" /></button>
              </span>
              <button type="button" class="pg-small" aria-label="Add a file" title="Add a file" @click="addFile"><Icon name="plus" /></button>
            </div>
            <div class="pg-more">
              <button type="button" aria-label="Settings" title="Settings" :aria-expanded="menu === 'settings'" @click="toggleMenu('settings')"><Icon name="settings" /><span>Settings</span></button>
              <div v-if="menu === 'settings'" class="pg-menu"><label><input v-model="wrap" type="checkbox">Wrap lines</label></div>
            </div>
          </div>
          <div ref="host" class="pg-code"></div>
          <div class="pg-symbols" aria-label="Symbols">
            <button v-for="symbol in symbols" :key="symbol" type="button" @pointerdown.prevent @click="editor.insert(symbol)">{{ symbol }}</button>
          </div>
        </section>
        <div class="pg-split" role="separator" aria-orientation="vertical" tabindex="0" aria-label="Width of the editor" :aria-valuenow="Math.round(layout.editor)" aria-valuemin="20" aria-valuemax="80" @pointerdown="resize('editor', $event)" @keydown="resize('editor', $event)" @dblclick="layout.editor = 54"></div>
        <section ref="side" class="pg-side" :style="{ '--game': layout.game + 'fr', '--log': 100 - layout.game + 'fr' }">
          <div class="pg-game">
            <div class="player-screen" :style="{ '--ratio': ratio }">
              <iframe
                v-if="state === 'running'" ref="frame" :key="run" :src="withBase('/play/index.html') + '?live&reload'"
                title="Your game" allow="autoplay; fullscreen; gamepad; clipboard-read; clipboard-write"
              ></iframe>
              <button v-else type="button" class="pg-start" :disabled="state === 'compiling'" @click="start">
                <Icon v-if="state !== 'compiling'" name="play" />{{ state === 'compiling' ? 'Compiling' : 'Run' }}
              </button>
            </div>
            <div v-if="state === 'running' && keys.length" class="player-keys">
              <button
                v-for="[code, label, name] in keys" :key="code" type="button" :aria-label="name"
                @pointerdown.prevent="$event.currentTarget.setPointerCapture($event.pointerId); press(code, true)"
                @pointerup="press(code, false)" @pointercancel="press(code, false)" @contextmenu.prevent
              >{{ label }}</button>
            </div>
            <div v-if="item || state === 'running'" class="pg-help">
              <p>{{ item?.help }}</p>
              <button v-if="state === 'running'" type="button" :aria-label="big ? 'Make the game smaller' : 'Enlarge the game'" :title="big ? 'Make the game smaller' : 'Enlarge the game'" @click="big = !big"><Icon :name="big ? 'minimize' : 'maximize'" /></button>
            </div>
          </div>
          <div class="pg-split flat" role="separator" aria-orientation="horizontal" tabindex="0" aria-label="Height of the game" :aria-valuenow="Math.round(layout.game)" aria-valuemin="20" aria-valuemax="80" @pointerdown="resize('game', $event)" @keydown="resize('game', $event)" @dblclick="layout.game = 62"></div>
          <div class="pg-panel">
            <div class="pg-head">
              <div class="pg-tabs" role="tablist" aria-label="Results">
                <button type="button" role="tab" :aria-selected="tab === 'output'" @click="openTab('output')">Output</button>
                <button type="button" role="tab" :aria-selected="tab === 'problems'" :class="{ bad: mistakes }" @click="openTab('problems')">Problems<i v-if="problems.length">{{ problems.length }}</i></button>
                <button type="button" role="tab" :aria-selected="tab === 'assets'" @click="openTab('assets')">Assets</button>
              </div>
              <button type="button" class="pg-fold" :aria-label="results ? 'Fold the results' : 'Show the results'" :title="results ? 'Fold the results' : 'Show the results'" :aria-expanded="results" @click="toggleResults"><Icon name="chevron-down" /></button>
            </div>
            <div v-if="tab === 'output' && results && output.length" class="pg-tools">
              <label><Icon name="search" /><input v-model="wanted" type="search" placeholder="Find" aria-label="Find in the output"></label>
              <button type="button" aria-label="Copy the output" @click="copyOutput"><Icon name="copy" />Copy</button>
            </div>
            <div v-show="results && tab === 'output'" ref="log" class="pg-output" tabindex="0" role="log" aria-label="Output">
              <span v-for="(line, n) in lines" :key="n" :class="{ bad: line.bad }">{{ line.text }}</span>
              <p v-if="!lines.length">{{ output.length ? 'No line has this text.' : 'Text from print() appears here.' }}</p>
            </div>
            <div v-show="results && tab === 'problems'" class="pg-problems" tabindex="0" aria-label="Problems">
              <button v-for="(problem, n) in problems" :key="n" type="button" :class="problem.error ? 'bad' : 'odd'" @click="jump(problem)">
                {{ (problem.file ? `${problem.file}:${problem.line}:${problem.column}: ` : '') + problem.text }}
              </button>
              <p v-if="!problems.length">No problems.</p>
            </div>
            <div v-show="results && tab === 'assets'" class="pg-assets" tabindex="0">
              <p>Use these names in your code, such as <code>texture("ship.png")</code>.</p>
              <label class="pg-file">Add your own files <input type="file" multiple @change="addAssets"></label>
              <p v-if="own.size">Your files stay on this page and are gone after you close it.</p>
              <ul>
                <li v-for="name in own.keys()" :key="name"><code>{{ name }}</code> (yours)</li>
                <li v-for="name in assets" :key="name"><code>{{ name }}</code></li>
              </ul>
            </div>
          </div>
        </section>
      </div>
    </div>
    <div class="pg-status" role="status">
      <span class="pg-state" :class="[state, { bad: mistakes, odd: fresh === 'restart' }]">{{ status }}</span>
      <button v-if="fresh === 'restart' && state === 'running'" type="button" :title="reason" @click="start">Restart to use it: {{ reason }}</button>
      <button type="button" class="pg-keys" @click="shortcuts.showModal()"><Icon name="keyboard" />Shortcuts</button>
      <span class="pg-place">Line {{ cursor[0] }}, column {{ cursor[1] }}</span>
    </div>
    <dialog ref="shortcuts" class="pg-shortcuts" @click="$event.target === shortcuts && shortcuts.close()">
      <h2>Keyboard shortcuts</h2>
      <dl>
        <template v-for="[key, text] in [
          ['Ctrl+Enter', 'Run or restart'], ['Ctrl+Space', 'Complete the word'], ['F12', 'Go to the definition'], ['Shift+Alt+F', 'Format the code'],
          ['Ctrl+F', 'Find and replace'], ['Ctrl+/', 'Turn lines into comments'], ['Alt+Up, Alt+Down', 'Move a line'], ['Ctrl+D', 'Select the next equal word'],
          ['Ctrl+Shift+[, Ctrl+Shift+]', 'Fold and unfold'], ['F8', 'Go to the next problem'], ['Esc, then Tab', 'Leave the editor']
        ]" :key="key"><dt><kbd>{{ key }}</kbd></dt><dd>{{ text }}</dd></template>
      </dl>
      <p>On a Mac, use Cmd instead of Ctrl.</p>
      <form method="dialog"><button>Close</button></form>
    </dialog>
  </main>
</template>
