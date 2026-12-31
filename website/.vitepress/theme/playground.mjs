import { withBase } from 'vitepress'

const url = file => withBase('/play/' + file)

let worker
let serial = 0
const waiting = new Map()

// Runs a job of public/play/worker.js.
export function ask(job, data = {}) {
  if (!worker) {
    worker = new Worker(url('worker.js'))
    worker.onmessage = ({ data }) => {
      const { done, fail } = waiting.get(data.id)
      waiting.delete(data.id)
      if (data.error) fail(new Error(data.error))
      else done(data.result)
    }
    worker.onerror = () => {
      for (const { fail } of waiting.values()) fail(new Error('The compiler could not start in this browser.'))
      waiting.clear()
      worker = undefined
    }
    assetNames().then(names => ask('assets', { names: [...names.keys()] })).catch(() => {})
  }
  return new Promise((done, fail) => {
    waiting.set(++serial, { done, fail })
    worker.postMessage({ id: serial, job, ...data })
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

// Every asset that the code names.
async function used(files, own) {
  const text = Object.values(files).join('\n')
  const parts = [...own]
  for (const [name, id] of await assetNames()) {
    if (own.has(name) || name in files || !text.includes('"' + name + '"')) continue
    if (!packs.has(id)) packs.set(id, unpack(id).catch(error => { packs.delete(id); throw error }))
    parts.push([name, (await packs.get(id)).get('assets/' + name)])
  }
  return parts
}

// Joins the bytecode with the shaders and assets.
export async function pack(game, files, own) {
  const shaders = Object.entries(files).filter(([name]) => name.endsWith('.rksl')).map(([name, source]) => [name, new TextEncoder().encode(source)])
  const parts = [['game.rbc', game], ...[...shaders, ...await used(files, own)].map(([name, bytes]) => ['assets/' + name, bytes])]
  const head = new TextEncoder().encode(JSON.stringify(parts.map(([name, bytes]) => [name, bytes.length])))
  const size = new Uint8Array(4)
  new DataView(size.buffer).setUint32(0, head.length, true)
  return new Uint8Array(await new Blob(['CSTL', size, head, ...parts.map(part => part[1])]).arrayBuffer())
}

const crcTable = Array.from({ length: 256 }, (_, n) => {
  for (let k = 0; k < 8; k++) n = n & 1 ? 0xedb88320 ^ (n >>> 1) : n >>> 1
  return n >>> 0
})
function crc32(bytes) {
  let crc = 0xffffffff
  for (const byte of bytes) crc = crcTable[(crc ^ byte) & 255] ^ (crc >>> 8)
  return (crc ^ 0xffffffff) >>> 0
}

// A zip file without compression.
function zip(files) {
  const parts = []
  const directory = []
  let offset = 0
  for (const [name, bytes] of files) {
    const path = new TextEncoder().encode(name)
    const header = new DataView(new ArrayBuffer(46))
    header.setUint32(0, 0x02014b50, true)
    ;[20, 20, 0x800, 0, 0, 0x5a21].forEach((value, n) => header.setUint16(4 + n * 2, value, true))
    header.setUint32(16, crc32(bytes), true)
    header.setUint32(20, bytes.length, true)
    header.setUint32(24, bytes.length, true)
    header.setUint16(28, path.length, true)
    header.setUint32(42, offset, true)
    const local = new Uint8Array(30)
    new DataView(local.buffer).setUint32(0, 0x04034b50, true)
    local.set(new Uint8Array(header.buffer, 6, 26), 4)
    parts.push(local, path, bytes)
    directory.push(new Uint8Array(header.buffer), path)
    offset += 30 + path.length + bytes.length
  }
  const size = directory.reduce((sum, part) => sum + part.length, 0)
  const end = new DataView(new ArrayBuffer(22))
  end.setUint32(0, 0x06054b50, true)
  end.setUint16(8, files.length, true)
  end.setUint16(10, files.length, true)
  end.setUint32(12, size, true)
  end.setUint32(16, offset, true)
  return new Blob([...parts, ...directory, end.buffer], { type: 'application/zip' })
}

// A project for `rook run`, as a zip file.
export async function project(title, files, own) {
  const encoder = new TextEncoder()
  let name = title.toLowerCase().replace(/[^a-z0-9]+/g, '_').replace(/^_+|_+$/g, '') || 'game'
  if (/^\d/.test(name)) name = 'game_' + name
  const manifest = { name, entry: 'src/main.rk', dependencies: {} }
  const parts = [['.gitignore', encoder.encode('/out/\n')], ['rook.json', encoder.encode(JSON.stringify(manifest, null, 2) + '\n')]]
  for (const [file, text] of Object.entries(files)) parts.push([(file.endsWith('.rksl') ? 'assets/' : 'src/') + file, encoder.encode(text)])
  for (const [file, bytes] of await used(files, own)) parts.push(['assets/' + file, bytes])
  return { name: name + '.zip', data: zip(parts.map(([file, bytes]) => [name + '/' + file, bytes])) }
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

export const isCode = name => name.endsWith('.rk') || name.endsWith('.rook')
export const validName = name => /^[\w-]+(\/[\w-]+)*\.(rk|rook|rksl)$/.test(name)

// Older projects and shared links use .rook. Keep both files if the new name is taken.
function upgrade(files) {
  if (!files) return
  for (const name of Object.keys(files)) {
    const next = name.replace(/\.rook$/, '.rk')
    if (Object.hasOwn(files, next)) continue
    files[next] = files[name]
    delete files[name]
  }
}

export async function decode(text) {
  const bytes = Uint8Array.from(atob(text.replaceAll('-', '+').replaceAll('_', '/')), c => c.charCodeAt(0))
  const files = JSON.parse(new TextDecoder().decode(await pipe(bytes, new DecompressionStream('deflate-raw'))))
  upgrade(files)
  const entries = Object.entries(files)
  if (typeof files['main.rk'] !== 'string' || entries.some(([name, source]) => !validName(name) || typeof source !== 'string')) {
    throw new Error('Not a program')
  }
  return files
}

// Programs that the player wrote, newest first. They stay in this browser.
const storage = 'castrel-playground-programs'
export function loadPrograms() {
  try {
    const saved = JSON.parse(localStorage.getItem(storage))
    if (Array.isArray(saved?.programs)) {
      for (const program of saved.programs) upgrade(program.files)
      return saved
    }
  } catch {}
  const programs = []
  try {
    const old = JSON.parse(localStorage.getItem('castrel-playground'))
    upgrade(old)
    if (typeof old?.['main.rk'] === 'string') programs.push({ id: 'p1', name: 'My program', files: old })
  } catch {}
  return { programs, last: programs[0]?.id || '' }
}
export function savePrograms(state) {
  try {
    localStorage.setItem(storage, JSON.stringify(state))
    localStorage.removeItem('castrel-playground')
    return true
  } catch { return false }
}
