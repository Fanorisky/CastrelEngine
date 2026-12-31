import assert from 'node:assert/strict'
import { createHash } from 'node:crypto'
import { access, readFile, readdir, stat } from 'node:fs/promises'
import path from 'node:path'
import { games, samples } from '../.vitepress/theme/games.mjs'

const site = path.resolve(import.meta.dirname, '..')
const play = path.join(site, 'public/play')
const media = path.join(site, 'public/media')
const packs = JSON.parse(await readFile(path.join(play, 'packs.json'), 'utf8'))
const ids = [...Object.keys(games), ...Object.keys(samples)]
assert.deepEqual(Object.keys(packs).sort(), [...ids].sort(), 'Every demo needs one pack')

const shown = JSON.parse(await readFile(path.join(media, 'samples.json'), 'utf8'))

const files = await readdir(path.join(site, 'samples'))
const sources = files.filter(f => f.endsWith('.rk')).map(f => path.basename(f, '.rk'))
assert.deepEqual(sources.sort(), Object.keys(samples).sort(), 'Every sample needs an entry in games.mjs')

for (const id of ids) {
  const { size } = await stat(path.join(play, id + '.data'))
  assert.equal(size, packs[id].size, 'Stale pack for ' + id)
}
for (const id of Object.keys(samples)) {
  const hash = createHash('sha256').update(await readFile(path.join(site, 'samples', id + '.rk'))).digest('hex')
  assert.equal(packs[id].source, hash, 'Run build-play.sh again: ' + id + '.rk has changed')
  const picture = createHash('sha256').update(await readFile(path.join(media, 'sample-' + id + '.webp'))).digest('hex')
  assert.deepEqual(shown[id], { source: hash, files: packs[id].files, picture }, 'Run covers.mjs ' + id + ': the picture shows an older version')
  const shader = files.includes(id + '.rksl') && await readFile(path.join(site, 'samples', id + '.rksl'))
  const shaderHash = shader ? createHash('sha256').update(shader).digest('hex') : undefined
  assert.equal(packs[id].shader, shaderHash, 'Run build-play.sh again for the shader of ' + id)
  if (shader) assert.ok(packs[id].assets.includes(id + '.rksl'))
}
for (const id of Object.keys(games)) {
  for (const type of ['.webp', '.mp4']) await access(path.join(media, id + type))
}
for (const file of ['js', 'wasm', 'compat.js', 'compat.wasm']) await access(path.join(play, 'runtime.' + file))
const sizes = await Promise.all(['runtime.wasm', 'runtime.compat.wasm'].map(async file => (await stat(path.join(play, file))).size))
assert.ok((await readFile(path.join(play, 'index.html'), 'utf8')).includes(`const sizes = [${sizes.join(', ')}]`), 'The loading bar needs the sizes of the runtime')
for (const file of ['js', 'wasm']) await access(path.join(play, 'compiler.' + file))
console.log('Demo checks passed: ' + ids.length + ' packs')
