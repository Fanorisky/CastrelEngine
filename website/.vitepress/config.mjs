import { defineConfig } from 'vitepress'
import { readFileSync } from 'node:fs'
import path from 'node:path'
import { copyFile, mkdir, readdir } from 'node:fs/promises'
import { guide } from './guide.mjs'
import rookGrammar, { rksl } from './rook-grammar.mjs'

const apiModules = JSON.parse(readFileSync(path.resolve('.vitepress/generated/api-index.json'), 'utf8'))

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
const icons = JSON.parse(readFileSync(path.resolve('.vitepress/generated/icons.json'), 'utf8'))
const icon = name => `<svg class="icon" viewBox="0 0 24 24" aria-hidden="true">${icons[name]}</svg>`

// The outline of the theme answers a scroll late, when its page can be gone.
const outline = {
  name: 'castrel-outline',
  enforce: 'pre',
  transform(code, id) {
    if (!/theme-default\/composables\/outline\.js/.test(id)) return
    const fixed = code.replace('if (!isAsideEnabled.value)', 'if (!isAsideEnabled.value || !marker.value)')
    if (fixed === code) this.error('The outline of the theme has changed')
    return { code: fixed, map: null }
  }
}

export default defineConfig({
  vite: { plugins: [outline] },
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
    // A click on Run counts even if it comes before the page is ready. DemoPlayer.vue and GameGrid.vue look at it.
    ['script', {}, "addEventListener('click',function(e){var b=e.target.closest&&e.target.closest('.player-start,.player-run,[data-game]');if(b)window.castrelClick=b})"],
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
      { text: icon('layout-grid') + 'Samples', link: '/samples/', activeMatch: '^/samples/' },
      { text: icon('code') + 'Playground', link: '/playground' },
      { text: icon('trophy') + 'Showcase', link: '/showcase' },
      { text: icon('book-open') + 'Docs', link: '/guide/', activeMatch: '^/(guide|reference)/' },
      { text: icon('braces') + 'API', link: '/api/', activeMatch: '^/api/' },
      { text: icon('boxes') + 'Ecosystem', link: '/ecosystem' }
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
    sidebarMenuLabel: 'Pages',
    search: { provider: 'local' },
    socialLinks: [{ icon: 'github', link: 'https://github.com/Fanorisky/CastrelEngine' }]
  }
})
