import assert from 'node:assert/strict'
import { readFile, access } from 'node:fs/promises'
import path from 'node:path'
import { fileURLToPath } from 'node:url'

const site = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..')
const modules = JSON.parse(await readFile(path.join(site, '.vitepress/generated/api-index.json'), 'utf8'))
const input = modules.find(m => m.name === 'game.input')
const map = input?.types.find(t => t.name === 'InputMap')
assert(map, 'InputMap must be indexed')
assert(map.members.some(m => m.name === 'bindGamepad'), 'Public methods must be indexed')
assert(!map.members.some(m => m.name === 'bindings'), 'Private fields must be excluded')
assert(!input.functions.some(f => f.name.startsWith('castrel')), 'Native externs must be excluded')
for (const [moduleName, typeName, signature] of [
  ['game.tiles', 'TileSet', 'constructor(image: Int, width: Int, height: Int)'],
  ['game.state', 'Pool', 'constructor(create: fn() -> T, capacity: Int)'],
  ['three.camera', 'Perspective', 'constructor(fov: Float)']
]) {
  const type = modules.find(m => m.name === moduleName)?.types.find(t => t.name === typeName)
  const ctor = type?.members.find(e => e.kind === 'constructor')
  assert.equal(ctor?.anchor, 'member-constructor', 'Missing constructor for ' + typeName)
  const page = await readFile(path.join(site, type.href + '.md'), 'utf8')
  assert(page.includes('## Constructors\n') && page.includes(signature + '\n~~~'),
    'Incomplete signature for ' + typeName)
}
for (const mod of modules) {
  assert(!mod.functions.some(e => e.kind === 'constructor'), 'Constructor outside a type')
  const dir = path.join(site, mod.href)
  await access(path.join(dir, 'index.md'))
  for (const type of mod.types) {
    const page = await readFile(path.join(site, type.href + '.md'), 'utf8')
    const anchors = type.members.map(m => m.anchor)
    assert.equal(new Set(anchors).size, anchors.length, 'Member anchors must be unique')
    for (const anchor of anchors) assert(page.includes('{#' + anchor + '}'), 'Missing member anchor')
  }
}
console.log('API reference checks passed')
