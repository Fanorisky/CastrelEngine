import { defineConfig } from 'vitepress'
import { readFileSync } from 'node:fs'
import path from 'node:path'
import rookGrammar from './rook-grammar.mjs'

const apiModules = JSON.parse(readFileSync(path.resolve('.vitepress/generated/api-index.json'), 'utf8'))

export default defineConfig({
  title: 'Castrel Engine',
  description: 'Game development with Rook, CastleVM and Castrel Engine',
  base: process.env.CASTREL_SITE_BASE || '/CastrelEngine/',
  lang: 'en-US',
  appearance: 'force-dark',
  markdown: { languages: [rookGrammar] },
  cleanUrls: false,
  head: [['link', { rel: 'icon', type: 'image/svg+xml', href: (process.env.CASTREL_SITE_BASE || '/CastrelEngine/') + 'generated/castrel.svg' }]],
  themeConfig: {
    logo: '/generated/castrel.svg',
    siteTitle: 'Castrel',
    nav: [
      { text: 'Guide', link: '/guide/quick-start' },
      { text: 'API', link: '/api/' },
      { text: 'Showcase', link: '/showcase' },
      { text: 'Ecosystem', link: '/ecosystem' }
    ],
    sidebar: {
      '/guide/': [{ text: 'Getting started', items: [
        { text: 'Quick start', link: '/guide/quick-start' },
        { text: 'Engine guide', link: '/reference/engine-guide' },
        { text: 'Neon Relay walkthrough', link: '/reference/relay' },
        { text: 'Linux SDK', link: '/reference/sdk' }
      ] }],
      '/api/': [
        { text: 'Reference', items: [
          { text: 'Module index', link: '/api/' },
          { text: 'Source and lifecycle', link: '/api/lifecycle' }
        ] },
        { text: 'Modules', items: apiModules.map(m => ({
          text: m.name, link: m.href, collapsed: true,
          items: m.types.map(t => ({ text: t.name, link: t.href }))
        })) }
      ],
      '/reference/': [{ text: 'Engine reference', items: [
        { text: 'Engine guide', link: '/reference/engine-guide' },
        { text: 'Neon Relay', link: '/reference/relay' },
        { text: 'Performance', link: '/reference/performance' },
        { text: 'Linux SDK', link: '/reference/sdk' },
        { text: 'Quick start', link: '/guide/quick-start' }
      ] }]
    },
    search: { provider: 'local' },
    socialLinks: [{ icon: 'github', link: 'https://github.com/Fanorisky/CastrelEngine' }],
    footer: { message: 'Castrel Engine · MIT License', copyright: 'Castrel contributors' }
  }
})
