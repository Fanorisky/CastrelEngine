import { defineConfig } from 'vitepress'
import { readFileSync } from 'node:fs'
import path from 'node:path'
import rookGrammar from './rook-grammar.mjs'

const apiModules = JSON.parse(readFileSync(path.resolve('.vitepress/generated/api-index.json'), 'utf8'))

const base = process.env.CASTREL_SITE_BASE || '/CastrelEngine/'
const origin = process.env.CASTREL_SITE_ORIGIN || 'https://fanorisky.github.io'

const guide = [{ text: 'Guide', items: [
  { text: 'Quick start', link: '/guide/quick-start' },
  { text: 'Engine guide', link: '/reference/engine-guide' },
  { text: 'Neon Relay walkthrough', link: '/reference/relay' },
  { text: 'Linux SDK', link: '/reference/sdk' },
  { text: 'Performance', link: '/reference/performance' }
] }]

export default defineConfig({
  title: 'Castrel Engine',
  description: 'A free, open source engine for 2D and 3D games written in Rook. Runs on Linux, Windows, Android and the web.',
  base,
  lang: 'en-US',
  srcExclude: ['README.md'],
  markdown: { languages: [rookGrammar] },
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
      { text: 'Samples', link: '/samples/', activeMatch: '^/samples/' },
      { text: 'Showcase', link: '/showcase' },
      { text: 'Guide', link: '/guide/quick-start', activeMatch: '^/(guide|reference)/' },
      { text: 'API', link: '/api/', activeMatch: '^/api/' },
      { text: 'Ecosystem', link: '/ecosystem' }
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
