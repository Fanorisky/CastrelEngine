import { readFile, writeFile, mkdir, readdir, rm } from 'node:fs/promises'
import path from 'node:path'
import { fileURLToPath } from 'node:url'

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..')
const site = path.join(root, 'website')
const output = path.join(site, 'api/reference')
const repo = 'https://github.com/Fanorisky/CastrelEngine/blob/main/'
const summaries = {
  game: 'Application loop, scenes, 2D nodes, geometry and sprites.',
  three: '3D geometry, cameras, materials and rendering helpers.',
  'game.input': 'Action mappings, keyboard, mouse and gamepad input.',
  'game.image': 'Pictures as bytes, PNG files and textures.',
  'game.assets': 'Asynchronous asset loading and resource tickets.',
  'game.android': 'Messages to and from the Java and Kotlin code of a game.',
  'game.animation': 'Tweens, sequences and animation timelines.',
  'game.audio': 'Sound effects, music and audio buses.',
  'game.camera': '2D camera behavior and view control.',
  'game.debug': 'Values to tune while playing, commands, statistics and overlays.',
  'game.display': 'Window size, fullscreen, vsync, screenshots and the safe area.',
  'game.events': 'Signals and event subscriptions.',
  'game.graphics': '2D drawing and coordinate transforms.',
  'game.math': 'Gameplay math and random number streams.',
  'game.motion': 'How the player tilts and shakes a phone.',
  'game.particles': '2D particle emission and simulation.',
  'game.quality': 'Sharpness that follows the speed of the device.',
  'game.save': 'JSON data, preferences and save storage.',
  'game.shader': 'Custom RKSL shaders for sprites, 3D materials and the screen.',
  'game.sprites': 'Sprite atlases, regions and animation.',
  'game.state': 'Scene stacks, state machines and timing utilities.',
  'game.system': 'Platform, languages, clipboard, links and vibration.',
  'game.tables': 'Rows of JSON files as structs, checked while compiling.',
  'game.tasks': 'Cooperative tasks and scheduling.',
  'game.text': 'Font loading and text rendering.',
  'game.tiles': 'Tile sets and tile layers.',
  'game.touch': 'Simultaneous touch positions and edges.',
  'game.touchpad': 'On-screen buttons and analog sticks.',
  'game.ui': 'User interface controls, layout and focus.',
  'game.ui.cache': 'Keep an opaque panel on the GPU between frames.',
  'game.ui.code': 'An editor for code, with documents, undo and colors.',
  'game.ui.data': 'Trees and tables for game.ui.',
  'game.ui.forms': 'Forms with checks, calendars, tags and property grids.',
  'game.ui.play': 'Meters, cooldowns, radial menus, key binding and dialogue for games.',
  'game.ui.skin': 'Pictures, borders and shadows for controls.',
  'game.ui.widgets': 'More controls, menus and themes for game.ui.',
  'game.ui.windows': 'Windows, message boxes, menu bars, tab views and side bars.',
  'three.animation': 'Poses and animations of glTF models.',
  'three.camera': 'Perspective and orthographic cameras and camera controllers.',
  'three.debug': '3D debugging and visual guides.',
  'three.effects': 'Render targets and post-processing effects.',
  'three.environment': 'Scene environment and lighting settings.',
  'three.light': 'Directional, point and spot lights.',
  'three.material': 'Surface material settings for 3D rendering.',
  'three.math': '3D transforms, matrices and rotations.',
  'three.mesh': 'Mesh construction and geometry helpers.',
  'three.particles': '3D particle emission and simulation.',
  'three.scene': '3D scene nodes, transforms and world management.'
}

async function walk(dir) {
  const entries = await readdir(dir, { withFileTypes: true })
  const files = []
  for (const entry of entries.sort((a, b) => a.name.localeCompare(b.name))) {
    const p = path.join(dir, entry.name)
    if (entry.isDirectory()) files.push(...await walk(p))
    else if (entry.name.endsWith('.rk')) files.push(p)
  }
  return files
}

function compact(s) { return s.replace(/\s+/g, ' ').replace(/: __rook_\w+/g, '').trim() }
function slug(s) { return s.replace(/\./g, '-') }
function parse(source, file) {
  // Preserve offsets and newlines while hiding strings and comments from brace matching.
  const mask = source.replace(/"(?:\\.|[^"\\])*"|\/\/[^\n]*|\/\*[\s\S]*?\*\//g,
    s => s.replace(/[^\n]/g, ' '))
  const depth = new Int32Array(mask.length + 1)
  for (let i = 0; i < mask.length; i++) {
    depth[i + 1] = depth[i] + (mask[i] === '{' ? 1 : mask[i] === '}' ? -1 : 0)
  }
  const line = i => source.slice(0, i).split('\n').length
  const sourceUrl = i => repo + file + '#L' + line(i)
  function description(i) {
    const before = source.slice(0, i).split('\n')
    before.pop()
    if (/^\s*@asset\(/.test(before.at(-1))) before.pop()
    const lines = []
    while (before.length && /^\s*\/\//.test(before.at(-1))) {
      lines.unshift(before.pop().replace(/^\s*\/\/\s?/, '').trim().replaceAll('<', '&lt;'))
    }
    return before.length ? lines.join(' ') : ''
  }
  const namespace = mask.match(/^\s*namespace\s+([\w.]+)/m)?.[1] ??
    file.replace(/^lib\//, '').replace(/\.rk$/, '').replaceAll('/', '.')
  const types = []
  const typeRe = /^[ \t]*(?:(private|public)\s+)?(class|struct|enum|interface|trait)\s+([A-Za-z_]\w*)[^\n{]*\{/gm
  for (const m of mask.matchAll(typeRe)) {
    if (depth[m.index] !== 0) continue
    const open = m.index + m[0].lastIndexOf('{')
    let end = open + 1
    while (end < mask.length && depth[end] > 0) end++
    types.push({
      name: m[3], kind: m[2], hidden: m[1] === 'private',
      signature: compact(source.slice(m.index, open)), description: description(m.index),
      source: sourceUrl(m.index), open, end, members: []
    })
  }
  const functions = []
  const declRe = /^[ \t]*((?:(?:private|public|override|static|extern|inline|async|coroutine)[ \t]+)*)(?:(constructor)(?=[ \t]*\()|(fn|var|const|operator)[ \t]+([A-Za-z_]\w*|[^\w\s(]+))/gm
  for (const m of mask.matchAll(declRe)) {
    const [, modifiers, ctor, declaration, identifier] = m
    const kind = ctor || declaration
    const owner = types.find(t => m.index > t.open && m.index < t.end && depth[m.index] === 1)
    if (!owner && (ctor || depth[m.index] !== 0)) continue
    if (/\b(private|extern)\b/.test(modifiers) || owner?.hidden) continue
    let end = m.index + m[0].length
    if (ctor || kind === 'fn' || kind === 'operator') {
      let parens = 0
      while (end < mask.length) {
        const c = mask[end]
        if (parens === 0 && '{;\n'.includes(c)) break
        if (c === '(') parens++
        if (c === ')') parens--
        end++
      }
    } else {
      while (end < mask.length && !';\n}'.includes(mask[end])) end++
    }
    const entry = {
      name: identifier || ctor, kind,
      signature: compact(source.slice(m.index, end)),
      description: description(m.index), source: sourceUrl(m.index)
    }
    if (owner) owner.members.push(entry)
    else functions.push(entry)
  }
  return { name: namespace, source: repo + file, types: types.filter(t => !t.hidden), functions }
}

const files = (await walk(path.join(root, 'lib'))).filter(f =>
  /^lib\/(game|three)(?:\/|\.rk$)/.test(path.relative(root, f).split(path.sep).join('/')))
const modules = []
for (const f of files) {
  const rel = path.relative(root, f).split(path.sep).join('/')
  const mod = parse(await readFile(f, 'utf8'), rel)
  if (mod.types.length || mod.functions.length) modules.push(mod)
}
modules.sort((a, b) => a.name.localeCompare(b.name))
await rm(output, { recursive: true, force: true })
await mkdir(output, { recursive: true })
await mkdir(path.join(site, '.vitepress/generated'), { recursive: true })
const fence = s => '~~~rook\n' + s + '\n~~~\n'
const link = (m, t) => '/api/reference/' + slug(m.name) + '/' + t.name
function anchors(entries) {
  const seen = new Map()
  for (const e of entries) {
    const base = 'member-' + e.name.toLowerCase().replace(/[^a-z0-9]+/g, '-').replace(/-+$/, '')
    const count = (seen.get(base) || 0) + 1
    seen.set(base, count)
    e.anchor = base + (count > 1 ? '-' + count : '')
  }
}
function memberSection(title, entries) {
  if (!entries.length) return ''
  return '\n## ' + title + '\n' + entries.map(e =>
    '\n### ' + e.name + ' {#' + e.anchor + '}\n\n' + (e.description ? e.description + '\n\n' : '') +
    fence(e.signature) + '\n[View source](' + e.source + ')\n').join('')
}
const index = []
for (const mod of modules) {
  anchors(mod.functions)
  for (const t of mod.types) anchors(t.members)
  const dir = path.join(output, slug(mod.name))
  await mkdir(dir, { recursive: true })
  const summary = summaries[mod.name] || 'Rook API module.'
  let md = '# ' + mod.name + '\n\n' + summary + '\n\n[Module source](' + mod.source + ')\n'
  if (mod.types.length) {
    md += '\n## Types\n\n' + mod.types.map(t =>
      '- [' + t.name + '](' + link(mod, t) + ') · ' + t.kind +
      (t.description ? ' — ' + t.description : '')).join('\n') + '\n'
  }
  md += memberSection('Functions and constants', mod.functions)
  await writeFile(path.join(dir, 'index.md'), md)
  for (const t of mod.types) {
    let page = '[API reference](/api/) / [' + mod.name + '](/api/reference/' + slug(mod.name) + '/)\n\n'
    page += '# ' + t.name + '\n\n' + (t.description ? t.description + '\n\n' : '')
    page += fence(t.signature) + '\n[View source](' + t.source + ')\n'
    const base = t.signature.match(/\bextends\s+([A-Za-z_]\w*)/)?.[1]
    if (base) {
      const candidates = modules.flatMap(m => m.types.filter(x => x.name === base).map(x => ({ m, x })))
      const target = candidates.find(x => x.m === mod) || (candidates.length === 1 ? candidates[0] : null)
      if (target) page += '\nBase type: [' + base + '](' + link(target.m, target.x) + ')\n'
    }
    page += memberSection('Constructors', t.members.filter(e => e.kind === 'constructor'))
    page += memberSection('Fields', t.members.filter(e => e.kind === 'var' || e.kind === 'const'))
    page += memberSection('Methods', t.members.filter(e => e.kind === 'fn' || e.kind === 'operator'))
    await writeFile(path.join(dir, t.name + '.md'), page)
  }
  index.push({
    name: mod.name, slug: slug(mod.name), summary, href: '/api/reference/' + slug(mod.name) + '/',
    types: mod.types.map(t => ({
      name: t.name, kind: t.kind, description: t.description, href: link(mod, t),
      members: t.members.map(e => ({ name: e.name, kind: e.kind, anchor: e.anchor }))
    })),
    functions: mod.functions.map(f => ({ name: f.name, kind: f.kind, description: f.description, anchor: f.anchor }))
  })
}
await writeFile(path.join(site, '.vitepress/generated/api-index.json'), JSON.stringify(index))
console.log('API reference: ' + index.length + ' modules, ' + index.reduce((n, m) => n + m.types.length, 0) + ' types')
