import { withBase } from 'vitepress'

const url = file => withBase('/play/' + file)

let worker
let serial = 0
const waiting = new Map()

// Returns { text, game }. The text lists the problems, and the game is bytecode when `run` is set.
export function compile(files, run) {
  if (!worker) {
    worker = new Worker(url('worker.js'))
    worker.onmessage = ({ data }) => {
      waiting.get(data.id)?.(data)
      waiting.delete(data.id)
    }
    worker.onerror = () => {
      for (const done of waiting.values()) done({ text: 'The compiler could not start in this browser.', game: null })
      waiting.clear()
      worker = undefined
    }
  }
  const pick = shader => Object.fromEntries(Object.entries(files).filter(([name]) => name.endsWith('.rksl') === shader))
  return new Promise(done => {
    waiting.set(++serial, done)
    worker.postMessage({ id: serial, code: pick(false), shaders: pick(true), run })
  })
}

async function download(name) {
  const response = await fetch(url(name))
  if (!response.ok) throw new Error('Could not download ' + name)
  return response
}

let index
const packs = new Map()

export async function assetNames() {
  index ??= download('packs.json').then(response => response.json())
  const names = new Map()
  const sorted = Object.entries(await index).sort((a, b) => a[1].size - b[1].size)
  for (const [id, pack] of sorted) for (const name of pack.assets) if (!names.has(name)) names.set(name, id)
  return names
}

// The files of a demo. web/loader.js describes the format.
async function unpack(id) {
  const bytes = new Uint8Array(await (await download(id + '.data')).arrayBuffer())
  let offset = 8 + new DataView(bytes.buffer).getUint32(4, true)
  const files = new Map()
  for (const [name, size] of JSON.parse(new TextDecoder().decode(bytes.subarray(8, offset)))) {
    files.set(name, bytes.subarray(offset, offset += size))
  }
  return files
}

// Joins the bytecode with the shaders and every asset that the code names.
export async function pack(game, files, own) {
  const parts = [['game.rbc', game]]
  const text = Object.values(files).join('\n')
  for (const [name, source] of Object.entries(files)) {
    if (name.endsWith('.rksl')) parts.push(['assets/' + name, new TextEncoder().encode(source)])
  }
  for (const [name, bytes] of own) parts.push(['assets/' + name, bytes])
  for (const [name, id] of await assetNames()) {
    if (own.has(name) || name in files || !text.includes('"' + name + '"')) continue
    if (!packs.has(id)) packs.set(id, unpack(id).catch(error => { packs.delete(id); throw error }))
    parts.push(['assets/' + name, (await packs.get(id)).get('assets/' + name)])
  }
  const head = new TextEncoder().encode(JSON.stringify(parts.map(([name, bytes]) => [name, bytes.length])))
  const size = new Uint8Array(4)
  new DataView(size.buffer).setUint32(0, head.length, true)
  return new Uint8Array(await new Blob(['CSTL', size, head, ...parts.map(part => part[1])]).arrayBuffer())
}

async function pipe(bytes, stream) {
  return new Uint8Array(await new Response(new Blob([bytes]).stream().pipeThrough(stream)).arrayBuffer())
}

export async function encode(files) {
  const bytes = await pipe(new TextEncoder().encode(JSON.stringify(files)), new CompressionStream('deflate-raw'))
  let text = ''
  for (const byte of bytes) text += String.fromCharCode(byte)
  return btoa(text).replaceAll('+', '-').replaceAll('/', '_').replace(/=+$/, '')
}

export const validName = name => /^[\w-]+(\/[\w-]+)*\.(rook|rksl)$/.test(name)

export async function decode(text) {
  const bytes = Uint8Array.from(atob(text.replaceAll('-', '+').replaceAll('_', '/')), c => c.charCodeAt(0))
  const files = JSON.parse(new TextDecoder().decode(await pipe(bytes, new DecompressionStream('deflate-raw'))))
  const entries = Object.entries(files)
  if (typeof files['main.rook'] !== 'string' || entries.some(([name, source]) => !validName(name) || typeof source !== 'string')) {
    throw new Error('Not a program')
  }
  return files
}

const KEYWORDS = new Set(('import as namespace class extends implements struct enum interface trait fn constructor operator ' +
  'coroutine comptime extern private async await yield override static const let var return if else for in while match break ' +
  'continue this super true false test shader kernel module uniform varying shared buffer option instance workgroup vertex ' +
  'fragment compute discard mut').split(' '))
const escape = text => text.replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;')

export function highlight(source) {
  return source.replace(/(\/\/.*)|("(?:\\.|[^"\\\n])*"?)|\b(0x[\da-fA-F]+|\d+(?:\.\d+)?)\b|\b([A-Za-z_]\w*)\b|[&<>]/g,
    (all, comment, text, number, word) => {
      const kind = comment ? 'c' : text ? 's' : number ? 'n'
        : !word ? '' : KEYWORDS.has(word) ? 'k' : /^[A-Z]/.test(word) ? 't' : ''
      return kind ? `<span class="${kind}">${escape(all)}</span>` : escape(all)
    })
}
