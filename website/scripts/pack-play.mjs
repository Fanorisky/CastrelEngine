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
  packs[id] = {
    title: await readFile(path.join(work, 'packs', id, 'title'), 'utf8'),
    ...(source && { source: createHash('sha256').update(source).digest('hex') }),
    ...(shader && { shader: createHash('sha256').update(shader).digest('hex') }),
    size: (await stat(path.join(out, id + '.data'))).size,
    // The playground takes the files that a program names from these packs.
    assets: (await readdir(path.join(work, 'packs', id, 'assets'), { recursive: true, withFileTypes: true }))
      .filter(file => file.isFile())
      .map(file => path.relative(path.join(work, 'packs', id, 'assets'), path.join(file.parentPath, file.name)))
      .sort()
  }
}
const page = path.join(out, 'index.html')
const sizes = await Promise.all(['runtime.wasm', 'runtime.compat.wasm'].map(async file => (await stat(path.join(out, file))).size))
await writeFile(page, (await readFile(page, 'utf8')).replace(/^const sizes = .*$/m, `const sizes = [${sizes.join(', ')}]`))
await writeFile(path.join(out, 'packs.json'), JSON.stringify(packs) + '\n')
