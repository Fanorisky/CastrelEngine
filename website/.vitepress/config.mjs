import { defineConfig } from 'vitepress'
import { readFileSync } from 'node:fs'
import path from 'node:path'
import rookGrammar, { rksl } from './rook-grammar.mjs'

const apiModules = JSON.parse(readFileSync(path.resolve('.vitepress/generated/api-index.json'), 'utf8'))

const base = process.env.CASTREL_SITE_BASE || '/CastrelEngine/'
const origin = process.env.CASTREL_SITE_ORIGIN || 'https://fanorisky.github.io'

const guide = [
  { text: 'Start', collapsed: false, items: [
    { text: 'Overview', link: '/guide/' },
    { text: 'Installation', link: '/guide/installation' },
    { text: 'Quick start', link: '/guide/quick-start' },
    { text: 'Your first game', link: '/guide/first-game' },
    { text: 'Your first phone game', link: '/guide/phone-game' },
    { text: 'Projects and commands', link: '/guide/project' },
    { text: 'Rook for game code', link: '/guide/language' }
  ] },
  { text: 'Core', collapsed: false, items: [
    { text: 'The game loop', link: '/guide/game-loop' },
    { text: 'Scenes', link: '/guide/scenes' },
    { text: 'Scene graph', link: '/guide/nodes' },
    { text: 'Window and display', link: '/guide/window' },
    { text: 'Assets', link: '/guide/assets' },
    { text: 'Data tables', link: '/guide/tables' },
    { text: 'Save data', link: '/guide/save-data' },
    { text: 'Signals', link: '/guide/signals' },
    { text: 'Timers and coroutines', link: '/guide/timers' },
    { text: 'Game state', link: '/guide/state' },
    { text: 'Math and random', link: '/guide/math' }
  ] },
  { text: '2D graphics', collapsed: false, items: [
    { text: 'Drawing', link: '/guide/drawing' },
    { text: 'Transforms and blending', link: '/guide/transforms' },
    { text: 'Sprites', link: '/guide/sprites' },
    { text: 'Animation clips', link: '/guide/animation' },
    { text: 'Tweens and timelines', link: '/guide/tweens' },
    { text: 'Tile maps', link: '/guide/tiles' },
    { text: 'Levels from Tiled and LDtk', link: '/guide/level-editors' },
    { text: '2D camera', link: '/guide/camera' },
    { text: 'Collisions', link: '/guide/collisions' },
    { text: 'Pathfinding', link: '/guide/pathfinding' },
    { text: 'Text and fonts', link: '/guide/text' },
    { text: '2D particles', link: '/guide/particles' },
    { text: 'Light and shadow', link: '/guide/lighting-2d' }
  ] },
  { text: 'Input', collapsed: false, items: [
    { text: 'Keyboard and mouse', link: '/guide/keyboard-mouse' },
    { text: 'Actions and gamepads', link: '/guide/actions' },
    { text: 'Touch', link: '/guide/touch' },
    { text: 'Typing and device', link: '/guide/device' }
  ] },
  { text: 'Interface and sound', collapsed: false, items: [
    { text: 'User interface', link: '/guide/ui' },
    { text: 'Controls', link: '/guide/ui-controls' },
    { text: 'Layout and themes', link: '/guide/ui-layout' },
    { text: 'Sound and music', link: '/guide/audio' },
    { text: 'Several languages', link: '/guide/localization' }
  ] },
  { text: '3D graphics', collapsed: false, items: [
    { text: 'Your first 3D scene', link: '/guide/3d-start' },
    { text: '3D objects', link: '/guide/3d-nodes' },
    { text: 'Meshes and models', link: '/guide/models' },
    { text: 'Materials', link: '/guide/materials' },
    { text: 'Lights', link: '/guide/lights' },
    { text: 'Sky, fog and shadows', link: '/guide/sky' },
    { text: '3D cameras', link: '/guide/3d-cameras' },
    { text: '3D particles', link: '/guide/3d-particles' },
    { text: 'Effects and render targets', link: '/guide/effects' },
    { text: '3D math', link: '/guide/3d-math' },
    { text: '3D without a scene', link: '/guide/3d-low-level' }
  ] },
  { text: 'Shaders', collapsed: false, items: [
    { text: 'Write a shader', link: '/guide/shaders' },
    { text: 'Shaders in depth', link: '/guide/shaders-advanced' },
    { text: 'Kernels', link: '/guide/shaders-kernels' },
    { text: 'RKSL reference', link: '/guide/rksl' }
  ] },
  { text: 'Online', collapsed: false, items: [
    { text: 'Networking', link: '/guide/networking' },
    { text: 'Multiplayer', link: '/guide/multiplayer' }
  ] },
  { text: 'Quality', collapsed: false, items: [
    { text: 'Tests and replays', link: '/guide/testing' },
    { text: 'Debugging and hot reload', link: '/guide/debugging' },
    { text: 'Performance', link: '/guide/performance' },
    { text: 'Troubleshooting', link: '/guide/troubleshooting' }
  ] },
  { text: 'Publish', collapsed: false, items: [
    { text: 'Platforms', link: '/guide/platforms' },
    { text: 'Desktop', link: '/guide/desktop' },
    { text: 'Web', link: '/guide/web' },
    { text: 'Android', link: '/guide/android' },
    { text: 'Release on Google Play', link: '/guide/android-release' },
    { text: 'Java and Kotlin', link: '/guide/android-java' },
    { text: 'Release checklist', link: '/guide/checklist' },
    { text: 'Packages', link: '/guide/packages' },
    { text: 'Plugins', link: '/guide/plugins' }
  ] },
  { text: 'Look up', collapsed: false, items: [
    { text: 'Recipes', link: '/guide/recipes' },
    { text: 'Commands', link: '/guide/commands' },
    { text: 'rook.json', link: '/guide/manifest' },
    { text: 'Questions and answers', link: '/guide/faq' }
  ] },
  { text: 'More', collapsed: false, items: [
    { text: 'How Castrel works', link: '/guide/how-it-works' },
    { text: 'Example games', link: '/guide/example-games' },
    { text: 'Neon Relay walkthrough', link: '/reference/relay' },
    { text: 'Engine guide', link: '/reference/engine-guide' },
    { text: 'SDK contents', link: '/reference/sdk' },
    { text: 'Performance reports', link: '/reference/performance' }
  ] }
]

export default defineConfig({
  title: 'Castrel Engine',
  description: 'A free, open source engine for 2D and 3D games written in Rook. Runs on Linux, Windows, Android and the web.',
  base,
  lang: 'en-US',
  srcExclude: ['README.md'],
  markdown: { languages: [rookGrammar, rksl] },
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
      { text: 'Playground', link: '/playground' },
      { text: 'Showcase', link: '/showcase' },
      { text: 'Docs', link: '/guide/', activeMatch: '^/(guide|reference)/' },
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
