import { defineConfig } from 'vitepress'
import { readFileSync } from 'node:fs'
import path from 'node:path'
import { copyFile, mkdir, readdir } from 'node:fs/promises'
import { guide } from './guide.mjs'
import rookGrammar, { rksl } from './rook-grammar.mjs'

const apiModules = JSON.parse(readFileSync(path.resolve('.vitepress/generated/api-index.json'), 'utf8'))

// The newest published release.
const release = '0.3.0'

const base = process.env.CASTREL_SITE_BASE || '/CastrelEngine/'
const origin = process.env.CASTREL_SITE_ORIGIN || 'https://fanorisky.github.io'

// Programs that need nothing but the engine and the assets of the site open in the playground.
const packs = JSON.parse(readFileSync(path.resolve('public/play/packs.json'), 'utf8'))
const siteAssets = new Set(Object.values(packs).flatMap(pack => pack.assets))
const engineOnly = /^import (?!game\b|three\b|core$|math$|strings$|time$|collections$)/m
function playable(token) {
  if (!/^rook\b(?!.*ignore)/.test(token.info) || !/^\s*fn main\(/m.test(token.content) || !/\b(run|window)\(/.test(token.content)) return false
  if (engineOnly.test(token.content.replace(/ as \w+$/gm, ''))) return false
  return [...token.content.matchAll(/"([\w/-]+\.(?:png|jpg|wav|ogg|ttf|obj|gltf|glb|rksl|json|tmj|ldtk|csv|tsv|txt))"/g)].every(match => siteAssets.has(match[1]))
}
const icon = path => `<svg class="nav-icon" viewBox="0 0 20 20" aria-hidden="true"><path d="${path}"/></svg>`

export default defineConfig({
  title: 'Castrel Engine',
  description: 'A free, open source engine for 2D and 3D games written in Rook. Runs on Linux, Windows, Android and the web.',
  base,
  lang: 'en-US',
  srcExclude: ['README.md'],
  markdown: {
    languages: [rookGrammar, rksl],
    config(md) {
      const fence = md.renderer.rules.fence
      md.renderer.rules.fence = (tokens, at, ...rest) => {
        const html = fence(tokens, at, ...rest)
        return playable(tokens[at]) ? html.replace(/<\/div>\s*$/, '<button type="button" class="open-code">Open in Playground</button></div>') : html
      }
    }
  },
  // Every guide page is also there as plain text.
  async buildEnd({ srcDir, outDir }) {
    for (const folder of ['guide', 'reference']) {
      await mkdir(path.join(outDir, folder), { recursive: true })
      for (const name of await readdir(path.join(srcDir, folder))) {
        if (name.endsWith('.md')) await copyFile(path.join(srcDir, folder, name), path.join(outDir, folder, name.replace(/md$/, 'txt')))
      }
    }
  },
  cleanUrls: false,
  head: [
    ['link', { rel: 'icon', type: 'image/svg+xml', href: base + 'generated/castrel.svg' }],
    ['meta', { name: 'theme-color', content: '#231733' }],
    ['meta', { property: 'og:type', content: 'website' }],
    ['meta', { property: 'og:site_name', content: 'Castrel Engine' }],
    ['meta', { property: 'og:image', content: origin + base + 'media/social.jpg' }],
    ['meta', { name: 'twitter:card', content: 'summary_large_image' }]
  ],
  transformPageData(page) {
    if (page.params?.text) {
      page.title = page.params.title
      page.description = page.params.text
    }
  },
  themeConfig: {
    logo: '/generated/castrel.svg',
    siteTitle: 'Castrel',
    nav: [
      { text: icon('M3 3h5v5H3zM12 3h5v5h-5zM3 12h5v5H3zM12 12h5v5h-5z') + 'Samples', link: '/samples/', activeMatch: '^/samples/' },
      { text: icon('M7 6l-4 4 4 4M13 6l4 4-4 4') + 'Playground', link: '/playground' },
      { text: icon('M4 7h12a2 2 0 012 2l-1 6h-3l-2-3H8l-2 3H3L2 9a2 2 0 012-2zM7 9v2M6 10h2') + 'Showcase', link: '/showcase' },
      { text: icon('M10 5c-2-1.5-5-1.5-7-1v11c2-.5 5-.5 7 1 2-1.500 5-1.500 7-1V4c-2-.5-5-.5-7 1zM10 5v11') + 'Docs', link: '/guide/', activeMatch: '^/(guide|reference)/' },
      { text: icon('M7 3C5 3 5 5 5 7s0 3-2 3c2 0 2 1 2 3s0 4 2 4M13 3c2 0 2 2 2 4s0 3 2 3c-2 0-2 1-2 3s0 4-2 4') + 'API', link: '/api/', activeMatch: '^/api/' },
      { text: icon('M10 3l6 3.500v7L10 17l-6-3.500v-7zM4 6.500l6 3.500 6-3.500M10 10v7') + 'Ecosystem', link: '/ecosystem' },
      { text: 'v' + release, link: 'https://github.com/Fanorisky/CastrelEngine/blob/main/CHANGELOG.md', noIcon: true }
    ],
    sidebar: {
      '/guide/': guide,
      '/reference/': guide,
      '/api/': [
        { text: 'Reference', items: [
          { text: 'Module index', link: '/api/' },
          { text: 'Source and lifecycle', link: '/api/lifecycle' }
        ] },
        { text: 'Modules', items: apiModules.map(m => ({
          text: m.name, link: m.href, collapsed: true,
          items: m.types.map(t => ({ text: t.name, link: t.href }))
        })) }
      ]
    },
    search: { provider: 'local' },
    socialLinks: [{ icon: 'github', link: 'https://github.com/Fanorisky/CastrelEngine' }]
  }
})
