import { createHash } from 'node:crypto'
import { readFile, stat, writeFile, readdir } from 'node:fs/promises'
import path from 'node:path'

const [work, out] = process.argv.slice(2)
const site = path.resolve(import.meta.dirname, '..')
const files = new Set(await readdir(path.join(site, 'samples')))
const packs = {}
for (const id of (await readdir(path.join(work, 'packs'))).sort()) {
  const source = files.has(id + '.rook') && await readFile(path.join(site, 'samples', id + '.rook'))
  const shader = files.has(id + '.rksl') && await readFile(path.join(site, 'samples', id + '.rksl'))
  const folder = path.join(work, 'packs', id, 'assets')
  // The playground takes the files that a program names from these packs.
  const assets = (await readdir(folder, { recursive: true, withFileTypes: true }))
    .filter(file => file.isFile()).map(file => path.relative(folder, path.join(file.parentPath, file.name))).sort()
  const digest = createHash('sha256')
  for (const name of assets) digest.update(name).update(await readFile(path.join(folder, name)))
  packs[id] = {
    title: await readFile(path.join(work, 'packs', id, 'title'), 'utf8'),
    ...(source && { source: createHash('sha256').update(source).digest('hex'), files: digest.digest('hex') }),
    ...(shader && { shader: createHash('sha256').update(shader).digest('hex') }),
    size: (await stat(path.join(out, id + '.data'))).size,
    assets
  }
}
const page = path.join(out, 'index.html')
const sizes = await Promise.all(['runtime.wasm', 'runtime.compat.wasm'].map(async file => (await stat(path.join(out, file))).size))
await writeFile(page, (await readFile(page, 'utf8')).replace(/^const sizes = .*$/m, `const sizes = [${sizes.join(', ')}]`))
await writeFile(path.join(out, 'packs.json'), JSON.stringify(packs) + '\n')
