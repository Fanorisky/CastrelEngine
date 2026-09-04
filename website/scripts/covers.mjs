// Takes the pictures of the samples from the running programs, and notes which version they show.
// Usage: covers.mjs [ids separated by commas]. PLAYWRIGHT_PATH works as in check-playground.mjs.
import { createHash } from 'node:crypto'
import { createServer } from 'node:http'
import { readFile, writeFile } from 'node:fs/promises'
import { createRequire } from 'node:module'
import path from 'node:path'
import { samples } from '../.vitepress/theme/games.mjs'

const { chromium } = createRequire(import.meta.url)(process.env.PLAYWRIGHT_PATH || 'playwright')
const site = path.resolve(import.meta.dirname, '..')
const play = path.join(site, 'public/play')
const media = path.join(site, 'public/media')
const list = path.join(media, 'samples.json')
const ids = process.argv[2] ? process.argv[2].split(',') : Object.keys(samples)
// Input that brings a sample to a moment worth showing, as [frame, action, ...values] on a 1280 x 720 page.
const scenes = {
  clipping: [[30, 'move', 760, 300], [31, 'down'], [40, 'move', 860, 300]],
  autotile: [[30, 'move', 700, 420]],
  drag: [[30, 'move', 240, 160], [32, 'down'], [44, 'move', 560, 200], [56, 'move', 880, 240], [66, 'up'], [70, 'move', 420, 350], [74, 'down'], [90, 'move', 760, 330]],
  dialog: [[60, 'move', 640, 330], [62, 'down'], [66, 'up']],
  form: [[30, 'move', 260, 180], [31, 'down'], [35, 'up'], [40, 'type', 'Rowan']],
  'input-map': [[30, 'hold', 'ArrowRight'], [100, 'hold', 'Space']],
  parallax: [[30, 'hold', 'ArrowRight']],
  piano: [[80, 'hold', 'KeyD']],
  'save-data': [[340, 190], [560, 300], [760, 160], [930, 330], [1060, 220], [480, 430], [820, 460], [250, 400]].flatMap(([x, y], i) => [[30 + i * 8, 'move', x, y], [32 + i * 8, 'down'], [35 + i * 8, 'up']]),
  signals: [[60, 'move', 210, 560], [62, 'down'], [66, 'up']],
  sprites: [[40, 'hold', 'ArrowRight'], [58, 'hold', 'Space']],
  'tile-map': [[30, 'hold', 'ArrowRight']]
}
const frames = { timeline: 110, tweens: 36, coroutines: 60, dialog: 110, sprites: 72, drag: 100, filters: 190, 'tile-map': 130 }

const types = { '.html': 'text/html', '.js': 'text/javascript', '.wasm': 'application/wasm', '.json': 'application/json' }
const server = createServer(async (request, response) => {
  const name = path.basename(new URL(request.url, 'http://x').pathname)
  try {
    response.writeHead(200, { 'Content-Type': types[path.extname(name)] || 'application/octet-stream' }).end(await readFile(path.join(play, name)))
  } catch { response.writeHead(404).end() }
}).listen(0, '127.0.0.1')
await new Promise(done => server.once('listening', done))
const packs = JSON.parse(await readFile(path.join(play, 'packs.json'), 'utf8'))
const shown = JSON.parse(await readFile(list, 'utf8').catch(() => '{}'))
const browser = await chromium.launch({ args: ['--use-angle=swiftshader', '--enable-unsafe-swiftshader'] })
const waiting = [...ids]
const problems = []

async function cover(id) {
  // Effects of whole pictures take seconds per frame without a graphics card.
  const heavy = /tone-mapping|reflections|lamp-shadows|post-effects|shadows|spotlights|fog/.test(id)
  const page = await browser.newPage({ viewport: heavy ? { width: 640, height: 360 } : { width: 1280, height: 720 } })
  page.on('pageerror', error => problems.push(id + ': ' + error.message))
  // The game waits at each step, so that the picture shows exactly the wanted frame.
  await page.addInitScript(() => {
    globalThis.stopAt = 0
    // Every frame takes a sixtieth of a second, however long the drawing takes.
    const clock = performance.now.bind(performance)
    let time
    performance.now = () => time ?? clock()
    const next = requestAnimationFrame.bind(globalThis)
    const waiting = new Set()
    globalThis.requestAnimationFrame = done => {
      if (waiting.has(done)) return 0
      waiting.add(done)
      const step = () => {
        if (globalThis.castrelFrame && castrelFrame >= stopAt) return setTimeout(() => next(step), 5)
        waiting.delete(done)
        if (globalThis.castrelFrame) time = (time ?? clock()) + 1000 / 60
        done(performance.now())
      }
      return next(step)
    }
  })
  await page.goto(`http://127.0.0.1:${server.address().port}/index.html?game=${id}`)
  const frame = async number => {
    await page.evaluate(number => { globalThis.stopAt = number }, number)
    await page.waitForFunction(number => globalThis.castrelFrame >= number, number, { timeout: 90000, polling: 20 })
  }
  for (const [at, action, ...values] of scenes[id] || []) {
    await frame(at)
    if (action === 'move') await page.mouse.move(...values, { steps: 4 })
    else if (action === 'down' || action === 'up') await page.mouse[action]()
    else if (action === 'hold') await page.keyboard.down(values[0])
    else if (action === 'type') await page.keyboard.type(values[0], { delay: 40 })
    else await page.keyboard.press(values[0], { delay: 80 })
  }
  await frame(frames[id] || (heavy ? 60 : 150))
  const png = (await page.screenshot()).toString('base64')
  const webp = Buffer.from(await page.evaluate(async png => {
    const image = new Image()
    image.src = 'data:image/png;base64,' + png
    await image.decode()
    const canvas = Object.assign(document.createElement('canvas'), { width: 640, height: 360 })
    const paint = canvas.getContext('2d')
    paint.imageSmoothingQuality = 'high'
    paint.drawImage(image, 0, 0, 640, 360)
    return canvas.toDataURL('image/webp', 0.86).split(',')[1]
  }, png), 'base64')
  await page.close()
  await writeFile(path.join(media, 'sample-' + id + '.webp'), webp)
  shown[id] = { source: packs[id].source, files: packs[id].files, picture: createHash('sha256').update(webp).digest('hex') }
}

await Promise.all([0, 1, 2, 3].map(async () => {
  while (waiting.length) {
    const id = waiting.shift()
    const late = new Promise((_, fail) => setTimeout(fail, 150000, new Error('took too long')).unref())
    await Promise.race([cover(id), late]).catch(error => problems.push(id + ': ' + error.message.split('\n')[0]))
  }
}))
await browser.close()
server.close()
await writeFile(list, JSON.stringify(Object.fromEntries(Object.entries(shown).filter(([id]) => id in samples).sort()), null, 1) + '\n')
if (problems.length) {
  console.error(problems.join('\n'))
  process.exit(1)
}
console.log(ids.length + ' pictures')
