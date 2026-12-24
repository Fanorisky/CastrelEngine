import { createHash } from 'node:crypto'
import { readFile, writeFile, readdir } from 'node:fs/promises'
import path from 'node:path'

const [work, out] = process.argv.slice(2)

const runtime = await readFile(path.join(work, 'web/dist/index.js'), 'utf8')
const metadata = /\(\{files:\[\{filename:"\/game\/.*?\],remote_package_size:\d+\}\)/
if (!metadata.test(runtime)) throw new Error('Emscripten package metadata not found')
await writeFile(path.join(out, 'runtime.js'), runtime.replace(metadata, '(Module.castrelPack)'))

async function files(dir, prefix) {
  const found = []
  for (const entry of (await readdir(dir, { withFileTypes: true })).sort((a, b) => a.name < b.name ? -1 : 1)) {
    const full = path.join(dir, entry.name)
    if (entry.isDirectory()) found.push(...await files(full, prefix + entry.name + '/'))
    else found.push([prefix + entry.name, await readFile(full)])
  }
  return found
}

const site = path.resolve(import.meta.dirname, '..')
const packs = {}
for (const id of (await readdir(path.join(work, 'packs'))).sort()) {
  const dir = path.join(work, 'packs', id)
  const content = [
    ['/game/game.rbc', await readFile(path.join(dir, 'game.rbc'))],
    ...await files(path.join(dir, 'assets'), '/game/assets/')
  ]
  let offset = 0
  const list = content.map(([filename, data]) => ({ filename, start: offset, end: offset += data.length }))
  await writeFile(path.join(out, id + '.data'), Buffer.concat(content.map(([, data]) => data)))
  const source = await readFile(path.join(site, 'samples', id + '.rook')).catch(() => null)
  packs[id] = { title: await readFile(path.join(dir, 'title'), 'utf8'),
    ...(source && { source: createHash('sha256').update(source).digest('hex') }),
    pack: { files: list, remote_package_size: offset } }
}
await writeFile(path.join(out, 'packs.json'), JSON.stringify(packs) + '\n')
