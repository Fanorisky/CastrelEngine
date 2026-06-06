import { readFile, writeFile, mkdir, copyFile } from 'node:fs/promises'
import path from 'node:path'
import { fileURLToPath } from 'node:url'

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..')
const site = path.join(root, 'website')
const pages = {
  'docs/game.md': 'engine-guide',
  'docs/runner.md': 'runner',
  'docs/performance.md': 'performance',
  'SDK.md': 'sdk'
}
const repo = 'https://github.com/Fanorisky/CastrelEngine/blob/main/'
const raw = 'https://raw.githubusercontent.com/Fanorisky/CastrelEngine/main/'
function rewrite(url, source, image = false) {
  if (/^(?:[a-z][a-z+.-]*:|\/|#)/i.test(url)) return url
  const [file, fragment] = url.split('#')
  const target = path.posix.normalize(path.posix.join(path.posix.dirname(source), file))
  if (!image && pages[target]) return '/reference/' + pages[target] + (fragment ? '#' + fragment : '')
  const isImage = image || /\.(png|jpe?g|svg|webp|gif)$/i.test(target)
  return (isImage ? raw : repo) + target + (fragment ? '#' + fragment : '')
}
await mkdir(path.join(site, 'reference'), { recursive: true })
await mkdir(path.join(site, 'public/generated'), { recursive: true })
for (const name of ['install.sh', 'install.ps1']) await copyFile(path.join(root, 'tools', name), path.join(site, 'public', name))
for (const [source, name] of Object.entries(pages)) {
  let md = await readFile(path.join(root, source), 'utf8')
  md = md.replace(/(!?)\[([^\]]*)\]\(([^\s)]+)\)/g, (_, bang, label, url) =>
    bang + '[' + label + '](' + rewrite(url, source, !!bang) + ')')
  md = md.replace(/\b(src|href)="([^"]+)"/g, (_, attr, url) =>
    attr + '="' + rewrite(url, source, attr === 'src') + '"')
  await writeFile(path.join(site, 'reference', name + '.md'), md)
}
await copyFile(path.join(root, 'docs/media/castrel.svg'), path.join(site, 'public/generated/castrel.svg'))

await import('./generate-api.mjs')
