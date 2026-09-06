import { readFile, writeFile, mkdir, copyFile } from 'node:fs/promises'
import path from 'node:path'
import { fileURLToPath } from 'node:url'

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..')
const site = path.join(root, 'website')
const pages = {
  'docs/game.md': 'engine-guide',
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

const modules = path.join(site, 'node_modules')
const parts = [...['autocomplete', 'commands', 'language', 'lint', 'search', 'state', 'view'].map(name => '@codemirror/' + name),
  '@lezer/common', '@lezer/highlight', '@lezer/lr', '@marijn/find-cluster-break', 'crelt', 'style-mod', 'w3c-keyname']

// The icons that the site uses, as the inside of a 24 x 24 drawing.
const icons = {}
for (const name of `activity arrow-right arrow-up arrow-up-right book-open box boxes braces check chevron-down chevron-right code copy download ellipsis file-text gamepad-2 grip house image
  joystick keyboard layout-grid link map maximize menu minimize package panel-left pencil play plus rocket rotate-ccw search server settings sliders-horizontal
  square sun tag trash-2 trophy x zap`.split(/\s+/)) {
  const svg = await readFile(path.join(modules, 'lucide-static/icons', name + '.svg'), 'utf8')
  icons[name] = svg.replace(/^[\s\S]*?<svg[^>]*>|<\/svg>\s*$/g, '').replace(/\s+/g, ' ').trim()
}
await mkdir(path.join(site, '.vitepress/generated'), { recursive: true })
await writeFile(path.join(site, '.vitepress/generated/icons.json'), JSON.stringify(icons))
parts.push('lucide-static')

const licenses = await Promise.all(parts.map(async name => name + '\n\n' + await readFile(path.join(modules, name, 'LICENSE'), 'utf8')))
await writeFile(path.join(site, 'public/generated/editor-licenses.txt'), licenses.join('\n' + '-'.repeat(72) + '\n\n'))

await import('./generate-api.mjs')
